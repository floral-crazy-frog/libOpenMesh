/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "openmesh_internal.h"
#include "openmesh_contract.h"

#include <string.h>

enum {
    OM_MESH3_HOP1_DELAY_FAMILY_MASK = 0x01,
    OM_MESH3_HOP1_DELAY_ARMED = 0x02
};
static uint32_t now_us(const OMMesh3 *m)
{
    return m->clock.now_us ? m->clock.now_us(m->clock_ctx) : 0;
}

static uint32_t rnd(const OMMesh3 *m)
{
    return m->clock.rand ? m->clock.rand(m->clock_ctx) : 0;
}

static uint32_t stamp_rx(const OMMesh3 *m, const OMMesh3In *in)
{
    uint32_t rx = in->rx_time_us ? in->rx_time_us : now_us(m);
    return om_backproject_us(
        rx,
        in->hdr.transmit_age_10us,
        om_airtime_us(m->us_per_byte, in->hdr.body_length)
    );
}

static uint32_t frame_prefix24(const uint8_t *frame)
{
    return (uint32_t)frame[MESH3_OUTER_HEADER_SIZE]
        | ((uint32_t)frame[MESH3_OUTER_HEADER_SIZE + 1] << 8)
        | ((uint32_t)frame[MESH3_OUTER_HEADER_SIZE + 2] << 16);
}

static unsigned ones(uint32_t x)
{
    unsigned n = 0;
    for (; x; x >>= 1)
        n += x & 1u;
    return n;
}

static int id_in(const uint32_t *ids, uint8_t n, uint32_t id)
{
    uint8_t i;
    for (i = 0; i < n; i++)
        if (ids[i] == id)
            return 1;
    return 0;
}

static uint32_t topo_last_seen_us(const OMMesh3Topo *topo)
{
    return topo->last_topology_us;
}

static uint32_t topo_age_us(const OMMesh3Topo *topo, uint32_t now)
{
    return now - topo_last_seen_us(topo);
}

static int topology_key_precedes(uint32_t local25, uint32_t candidate25)
{
    uint32_t local_low24 = local25 & MESH3_NODE_ID_LOW24_MASK;
    uint32_t candidate_low24 = candidate25 & MESH3_NODE_ID_LOW24_MASK;
    uint32_t local_family = local25 & MESH3_NODE_ID_FAMILY_BIT;
    uint32_t candidate_family = candidate25 & MESH3_NODE_ID_FAMILY_BIT;

    return local_low24 < candidate_low24
        || (local_low24 == candidate_low24 && local_family < candidate_family);
}

OMTopologyClusterSides om_topology_cluster_fold(
    uint32_t local25,
    uint32_t candidate25,
    uint32_t side_a_us,
    uint32_t side_b_us
)
{
    OMTopologyClusterSides sides = {
        .a_us = side_a_us,
        .b_us = side_b_us
    };
    if (topology_key_precedes(local25, candidate25))
        sides.b_us = 0;
    else
        sides.a_us = 0;
    return sides;
}

static void topology_changed(OMMesh3 *m)
{
    ++m->topology_generation;
}

static void clear_topo_slot(OMMesh3 *m, uint8_t slot)
{
    if (!m->topo[slot].used)
        return;
    if (m->topo[slot].topology_valid && m->topo_count)
        m->topo_count--;
    memset(&m->topo[slot], 0, sizeof m->topo[slot]);
    topology_changed(m);
}

static int find_topo_slot(const OMMesh3 *m, uint32_t origin)
{
    uint8_t i;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; i++)
        if (m->topo[i].used && m->topo[i].origin25 == origin)
            return i;
    return -1;
}

static int topo_slot_for(OMMesh3 *m, uint32_t origin)
{
    int existing = find_topo_slot(m, origin);
    uint8_t i;

    if (existing >= 0)
        return existing;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        if (m->topo[i].used)
            continue;
        memset(&m->topo[i], 0, sizeof m->topo[i]);
        m->topo[i].used = 1;
        m->topo[i].origin25 = origin;
        return i;
    }
    return -1;
}

static OMMesh3Peer *find_peer(OMMesh3 *m, uint32_t origin)
{
    uint8_t i;
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++)
        if (m->peers[i].used && m->peers[i].origin25 == origin)
            return &m->peers[i];
    return 0;
}

static int enqueue(
    OMMesh3 *m,
    const OMMesh3Tx *tx,
    uint32_t ready_us,
    uint8_t delay_meta,
    uint32_t origin_us
)
{
    uint8_t i;
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; i++) {
        if (m->q[i].used)
            continue;
        m->q[i].used = 1;
        m->q[i].tx = *tx;
        m->q[i].enqueue_us = now_us(m);
        m->q[i].ready_us = ready_us;
        m->q[i].origin_us = origin_us;
        m->q[i].delay_meta = delay_meta;
        return OM_MESH3_OK;
    }
    return OM_MESH3_ERR_FULL;
}

static int queue_has_space(const OMMesh3 *m)
{
    uint8_t i;
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; i++)
        if (!m->q[i].used)
            return 1;
    return 0;
}

static void local_hdr(
    OMMesh3 *m,
    OMMesh3Header *h,
    uint8_t type,
    uint8_t hop,
    uint32_t target,
    uint8_t body_len,
    int bcast
) {
    memset(h, 0, sizeof *h);
    h->flags = MESH3_FORMAT_FAMILY_ENCODED;
    if (type == MESH_PACKET_AUDIO_ORIGIN || type == MESH_PACKET_AUDIO_RELAY)
        h->flags |= MESH3_AUDIO_CODEC_FRAMES_PER_RECORD;
    if (bcast)
        h->flags |= MESH3_OUTER_BROADCAST_FLAG;
    h->origin25 = m->local25;
    h->previous_hop25 = m->local25;
    h->target25 = target;
    h->body_length = body_len;
    h->hop = hop;
    h->type = type;
    h->sequence = ++m->tx_seq;
}

static uint32_t select_target(OMMesh3 *m)
{
    uint32_t cand[OM_MESH3_TOPOLOGY_CAPACITY];
    uint8_t n = 0, i;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; i++) {
        const OMMesh3Topo *t = &m->topo[i];
        if (t->used && t->topology_valid && id_in(t->ids, t->id_count, m->local25))
            cand[n++] = t->origin25;
    }
    return n ? cand[rnd(m) % n] : MESH3_BROADCAST_COMPRESSED_NODE_ID;
}

int om_topology_requires_relay(const OMMesh3Topo *nodes, uint8_t node_capacity,
                               uint8_t topology_count, uint32_t origin,
                               uint32_t prev)
{
    uint8_t i, seen = 0;

    assert(!topology_count || (nodes && node_capacity));
    if (!topology_count)
        return 1;
    if (!nodes || !node_capacity || topology_count > node_capacity)
        return 1;
    for (i = 0; i < node_capacity; i++) {
        const OMMesh3Topo *t = &nodes[i];
        if (!t->used || !t->topology_valid)
            continue;
        ++seen;
        if (t->origin25 == origin || t->origin25 == prev
            || id_in(t->ids, t->id_count, origin)
            || id_in(t->ids, t->id_count, prev))
            continue;
        return 1;
    }
    return seen != topology_count;
}

static unsigned quality_floor(uint8_t topology_count, uint8_t quality_window)
{
    unsigned pct = topology_count >= 11 ? 90u : topology_count >= 7 ? 80u
        : topology_count >= 5 ? 70u : 60u;
    return (quality_window * pct) / 100u;
}

OMRelayDecision om_should_relay(const OMRelayInput *input)
{
    uint32_t mask;
    int quality;
    int relay_required;

    if (!input || !input->policy || !input->packet ||
        (input->topology_count && (!input->nodes || !input->node_capacity)))
        return OM_RELAY_NO;
    if (input->packet->hop >= input->policy->hop_limit)
        return OM_RELAY_NO;
    mask = input->policy->quality_window >= 32 ? 0xffffffffu
        : (1u << input->policy->quality_window) - 1u;
    relay_required = om_topology_requires_relay(
        input->nodes, input->node_capacity, input->topology_count,
        input->packet->origin25, input->packet->previous_hop25);
    if (!relay_required)
        return OM_RELAY_NO;
    quality = ones(input->rx_quality_bits & mask)
        > quality_floor(input->topology_count, input->policy->quality_window);
    if (quality)
        return OM_RELAY_YES_QUALIFIED;
    return input->fallback ? OM_RELAY_YES_FALLBACK : OM_RELAY_NO;
}

static int hop1_contention_ready(OMMesh3 *m, OMMesh3Qent *q, uint32_t now)
{
    uint32_t lower;
    uint32_t upper;
    uint32_t elapsed;
    uint32_t minimum_bucket;
    uint32_t random_range;
    uint32_t delay_ms;

    if (q->tx.kind != MESH_PACKET_AUDIO_RELAY || q->tx.hdr.hop != 1)
        return (int32_t)(now - q->ready_us) >= 0;
    if (q->delay_meta & OM_MESH3_HOP1_DELAY_ARMED)
        return (int32_t)(now - q->ready_us) >= 0;
    lower = (q->delay_meta & OM_MESH3_HOP1_DELAY_FAMILY_MASK)
        ? MESH3_RELAY_HOP1_FAMILY_1_MIN_US
        : MESH3_RELAY_HOP1_FAMILY_0_MIN_US;
    upper = (q->delay_meta & OM_MESH3_HOP1_DELAY_FAMILY_MASK)
        ? MESH3_RELAY_HOP1_FAMILY_1_MAX_US
        : MESH3_RELAY_HOP1_FAMILY_0_MAX_US;
    elapsed = now - q->enqueue_us;
    if (elapsed >= upper)
        return 1;
    minimum_bucket = elapsed < lower
        ? ((lower - elapsed) / MESH3_RELAY_HOP1_DELAY_BUCKET_US) + 1u : 0u;
    random_range = (upper - elapsed)
        - minimum_bucket * MESH3_RELAY_HOP1_DELAY_BUCKET_US;
    delay_ms = minimum_bucket + (rnd(m) % random_range)
        / MESH3_RELAY_HOP1_DELAY_BUCKET_US;
    q->ready_us = now + delay_ms * MESH3_RELAY_HOP1_DELAY_BUCKET_US;
    q->delay_meta |= OM_MESH3_HOP1_DELAY_ARMED;
    return delay_ms == 0;
}

static int maybe_relay(OMMesh3 *m, const OMMesh3In *in, OMMesh3Peer *p)
{
    OMMesh3Tx tx;
    OMRelayPolicy policy = {
        .quality_window = MESH3_RELAY_QUALITY_WINDOW,
        .fallback_budget = MESH3_RELAY_FALLBACK_BUDGET,
        .hop_limit = MESH3_AUDIO_RELAY_HOP_LIMIT,
    };
    OMRelayInput input = {
        .policy = &policy,
        .nodes = m->topo,
        .node_capacity = OM_MESH3_TOPOLOGY_CAPACITY,
        .topology_count = m->topo_count,
        .packet = &in->hdr,
        .rx_quality_bits = p->rx_bits,
        .fallback = p->fallback,
    };
    OMRelayDecision decision;
    uint8_t family;

    decision = om_should_relay(&input);
    if (decision == OM_RELAY_YES_QUALIFIED)
        p->fallback = policy.fallback_budget;
    else if (decision == OM_RELAY_YES_FALLBACK)
        p->fallback--;
    else
        return OM_MESH3_OK;

    memset(&tx, 0, sizeof tx);
    tx.kind = MESH_PACKET_AUDIO_RELAY;
    tx.hdr = in->hdr;
    tx.hdr.hop = (uint8_t)(in->hdr.hop + 1);
    tx.hdr.type = MESH_PACKET_AUDIO_RELAY;
    tx.hdr.previous_hop25 = m->local25;
    tx.hdr.transmit_age_10us = 0;
    tx.counter23 = in->counter23 & MESH3_RECORD_COUNTER_MASK;
    if (in->body)
        memcpy(tx.payload, in->body, MESH3_PAYLOAD_SIZE);
    if (tx.hdr.hop != 1)
        return enqueue(m, &tx, now_us(m), 0, p->origin_us);
    family = (uint8_t)(rnd(m) & 1u);
    return enqueue(m, &tx, now_us(m), family, p->origin_us);
}

static int rx_audio(OMMesh3 *m, const OMMesh3In *in, OMMesh3AudioOut *heard)
{
    OMMesh3Peer *p;
    uint8_t fc = (uint8_t)(in->hdr.flags & MESH3_AUDIO_CODEC_FRAME_COUNT_MASK);
    uint32_t pos, rec, steps;
    int first;

    /* Keep trusted decoded-data ingress safe as well as RF admission. */
    if (!m->replay_admit && m->local25 != OM_MESH3_NO_LOCAL_ID
        && (in->hdr.origin25 == m->local25 || in->hdr.previous_hop25 == m->local25))
        return OM_MESH3_ERR_SELF;
    if (!fc)
        fc = MESH3_AUDIO_CODEC_FRAMES_PER_RECORD;
    pos = mesh3_audio_position(in->counter23, fc);
    p = find_peer(m, in->hdr.origin25);
    if (!p) {
        uint8_t i;
        for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++) {
            if (!m->peers[i].used) {
                p = &m->peers[i];
                memset(p, 0, sizeof *p);
                p->used = 1;
                p->origin25 = in->hdr.origin25;
                break;
            }
        }
    }
    if (!p)
        return OM_MESH3_ERR_FULL;
    first = p->rx_bits == 0;
    if (!m->replay_admit && !first && !mesh3_audio_position_is_forward(pos, p->last_position))
        return OM_MESH3_ERR_POSITION;
    rec = (uint32_t)fc * MESH_AUDIO_CODEC_FRAME_SAMPLES;
    if (first)
        p->rx_bits = 1;
    else {
        steps = rec ? (pos - p->last_position) / rec : 1;
        if (!steps)
            steps = 1;
        p->rx_bits = steps >= 32 ? 1u : ((p->rx_bits << steps) | 1u);
    }
    p->last_position = pos;
    p->idle_ticks = 0;
    p->origin_us = stamp_rx(m, in);
    if (heard) {
        heard->origin25 = in->hdr.origin25;
        heard->position = pos;
        heard->origin_us = p->origin_us;
        if (in->body)
            memcpy(heard->payload, in->body, MESH3_PAYLOAD_SIZE);
        else
            memset(heard->payload, 0, MESH3_PAYLOAD_SIZE);
    }
    if (m->capabilities & OM_CAP_AUDIO_RELAY)
        (void)maybe_relay(m, in, p);
    return OM_MESH3_OK;
}

static int rx_topo(OMMesh3 *m, const OMMesh3In *in)
{
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS];
    uint32_t prior_ids[MESH3_TOPOLOGY_MAX_IDS];
    uint8_t n = 0, d;
    uint8_t prior_id_count;
    uint32_t seen_us;
    int origin_slot;
    OMMesh3Topo *t;
    uint8_t topology_was_valid;

    int rc = om_topology_parse(in->body, in->body_len, ids, &n);
    if (rc != OM_MESH3_OK)
        return rc;
    seen_us = in->rx_time_us ? in->rx_time_us : now_us(m);
    (void)om_topology_expire(m, seen_us);
    origin_slot = topo_slot_for(m, in->hdr.origin25);
    /* A valid, unknown type-2 origin is silently ignored at capacity. */
    if (origin_slot < 0)
        return OM_MESH3_OK;
    t = &m->topo[origin_slot];
    topology_was_valid = t->topology_valid;
    prior_id_count = t->id_count;
    memcpy(prior_ids, t->ids, sizeof prior_ids);
    if (in->hdr.origin25 == in->hdr.previous_hop25) {
        t->last_direct_us = seen_us;
        t->last_topology_us = seen_us;
        t->direct_origin_us = stamp_rx(m, in);
        t->phase_valid = 1;
        t->rssi_valid = in->metadata.ed_valid;
        if (t->rssi_valid)
            t->last_rssi_dbm = (int8_t)((int)in->metadata.ed - 94);
    } else {
        t->last_indirect_us = seen_us;
        t->last_topology_us = seen_us;
    }
    if (!t->topology_valid) {
        t->topology_valid = 1;
        m->topo_count++;
    }
    if (!t->history) {
        t->history = 1;
    } else {
        d = (uint8_t)(in->hdr.sequence - t->last_seq);
        t->history = (!d || d >= 31) ? 1u : ((t->history << d) | 1u);
    }
    t->last_seq = in->hdr.sequence;
    t->lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    t->last_topology_us = seen_us;
    t->origin_us = stamp_rx(m, in);
    memset(t->ids, 0, sizeof t->ids);
    t->id_count = n;
    if (n)
        memcpy(t->ids, ids, n * sizeof ids[0]);
    if (!topology_was_valid || prior_id_count != n
        || memcmp(prior_ids, ids, n * sizeof ids[0]) != 0)
        topology_changed(m);
    return OM_MESH3_OK;
}

static int rx_ed(OMMesh3 *m, const OMMesh3In *in)
{
    OMMesh3Tx tx;

    if (!(m->capabilities & OM_CAP_LINK_ED_RESPONSE))
        return OM_MESH3_OK;
    if (in->hdr.target25 != m->local25 || !in->metadata.ed_valid)
        return OM_MESH3_OK;
    if (!queue_has_space(m))
        return OM_MESH3_ERR_FULL;
    memset(&tx, 0, sizeof tx);
    tx.kind = MESH_PACKET_LINK_ED_RESPONSE;
    tx.control_body[0] = in->metadata.ed;
    local_hdr(m, &tx.hdr, MESH_PACKET_LINK_ED_RESPONSE, 0, in->hdr.origin25, MESH_LINK_ED_BODY_SIZE, 0);
    return enqueue(m, &tx, now_us(m), 0, now_us(m));
}

static int advert_precedes(const OMMesh3Topo *a, const OMMesh3Topo *b)
{
    unsigned a_history = ones(a->history);
    unsigned b_history = ones(b->history);

    if (a_history != b_history)
        return a_history > b_history;
    if (a->lifetime != b->lifetime)
        return a->lifetime > b->lifetime;
    return a->origin25 < b->origin25;
}

static uint8_t collect_advert(const OMMesh3 *m, uint32_t *ids)
{
    uint8_t candidates[OM_MESH3_TOPOLOGY_CAPACITY];
    uint8_t i, j, n = 0;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *t = &m->topo[i];
        if (t->used && t->topology_valid
            && t->lifetime >= MESH3_TOPOLOGY_EMIT_MIN_LIFETIME
            && ones(t->history) >= MESH3_TOPOLOGY_EMIT_MIN_RECEIVE_BITS)
            candidates[n++] = i;
    }
    for (i = 0; i < n && i < MESH3_TOPOLOGY_MAX_IDS; ++i) {
        uint8_t best = i;
        for (j = (uint8_t)(i + 1); j < n; ++j) {
            if (advert_precedes(&m->topo[candidates[j]], &m->topo[candidates[best]]))
                best = j;
        }
        if (best != i) {
            uint8_t swap = candidates[i];
            candidates[i] = candidates[best];
            candidates[best] = swap;
        }
        ids[i] = m->topo[candidates[i]].origin25;
    }
    return n < MESH3_TOPOLOGY_MAX_IDS ? n : MESH3_TOPOLOGY_MAX_IDS;
}

static uint32_t advert_phase(uint32_t time_us)
{
    return time_us % MESH3_ADVERT_PHASE_US;
}

static uint32_t advert_phase_forward(uint32_t from, uint32_t to)
{
    return to >= from ? to - from : MESH3_ADVERT_PHASE_US - from + to;
}

static int advert_nominal_cluster_keeps_slot(const OMMesh3 *m, uint32_t nominal)
{
    uint8_t i;

    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *topo = &m->topo[i];
        uint32_t phase;

        if (!topo->used || !topo->topology_valid || !topo->phase_valid)
            continue;
        phase = advert_phase(topo->direct_origin_us);
        if (phase == nominal && topology_key_precedes(m->local25, topo->origin25))
            return 1;
    }
    return 0;
}

typedef struct OMTopologyPhaseCandidate {
    uint32_t origin25;
    uint32_t a_us;
    uint32_t b_us;
} OMTopologyPhaseCandidate;

typedef struct OMTopologyClearanceAccumulator {
    uint32_t a_us;
    uint32_t b_us;
    uint8_t a_active;
    uint8_t b_active;
} OMTopologyClearanceAccumulator;

static void advert_accumulate_side(uint32_t value, uint32_t *minimum,
                                   uint8_t *active)
{
    if (!*active || value < *minimum) {
        *minimum = value;
        *active = 1;
    }
}

static void advert_accumulate_candidate(
    const OMMesh3 *m,
    const OMTopologyPhaseCandidate *candidate,
    uint8_t fold_cluster,
    OMTopologyClearanceAccumulator *accumulator
)
{
    if (fold_cluster) {
        OMTopologyClusterSides folded = om_topology_cluster_fold(
            m->local25, candidate->origin25,
            candidate->a_us, candidate->b_us);
        if (topology_key_precedes(m->local25, candidate->origin25))
            advert_accumulate_side(folded.a_us, &accumulator->a_us,
                                   &accumulator->a_active);
        else
            advert_accumulate_side(folded.b_us, &accumulator->b_us,
                                   &accumulator->b_active);
        return;
    }

    advert_accumulate_side(candidate->a_us, &accumulator->a_us,
                           &accumulator->a_active);
    advert_accumulate_side(candidate->b_us, &accumulator->b_us,
                           &accumulator->b_active);
}

/* Sena™ chooses one 20-ms offset around the nominal type-2 advertisement
 * deadline.  The lower offset wins a clearance tie, matching its strict
 * best-clearance comparison. */
static int8_t advert_threshold_recompute(const OMMesh3 *m, uint32_t now)
{
    uint32_t nominal = advert_phase(now + MESH3_ADVERT_NOMINAL_LEAD_US);
    OMTopologyPhaseCandidate temporary[OM_MESH3_TOPOLOGY_CAPACITY];
    OMTopologyClearanceAccumulator accumulator = {0, 0, 0, 0};
    uint32_t best_clearance = 0;
    int8_t best_offset = 0;
    uint8_t temporary_count = 0;
    uint8_t have_candidate = 0;
    uint8_t i;
    int offset;

    if (advert_nominal_cluster_keeps_slot(m, nominal))
        return 0;

    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *topo = &m->topo[i];
        OMTopologyPhaseCandidate candidate;

        if (!topo->used || !topo->topology_valid || !topo->phase_valid)
            continue;
        candidate.origin25 = topo->origin25;
        candidate.a_us = advert_phase_forward(
            advert_phase(topo->direct_origin_us), nominal);
        candidate.b_us = advert_phase_forward(
            nominal, advert_phase(topo->direct_origin_us));
        have_candidate = 1;
        if (candidate.a_us <= MESH3_TOPOLOGY_CLEARANCE_GUARD_US
            || candidate.b_us <= MESH3_TOPOLOGY_CLEARANCE_GUARD_US) {
            temporary[temporary_count++] = candidate;
        } else {
            advert_accumulate_candidate(m, &candidate, 0, &accumulator);
        }
    }
    for (i = 0; i < temporary_count; ++i) {
        const OMTopologyPhaseCandidate *candidate = &temporary[i];
        uint8_t fold_cluster = candidate->a_us <= MESH3_TOPOLOGY_CLUSTER_GUARD_US
            || candidate->b_us <= MESH3_TOPOLOGY_CLUSTER_GUARD_US;
        advert_accumulate_candidate(m, candidate, fold_cluster, &accumulator);
    }

    if (!have_candidate)
        return 0;

    for (offset = -MESH3_ADVERT_MAX_SLOT_OFFSET;
         offset <= MESH3_ADVERT_MAX_SLOT_OFFSET; ++offset) {
        int32_t a = (int32_t)accumulator.a_us
            - offset * MESH3_ADVERT_SLOT_SPACING_US;
        int32_t b = (int32_t)accumulator.b_us
            + offset * MESH3_ADVERT_SLOT_SPACING_US;
        uint32_t clearance = MESH3_ADVERT_PHASE_US / 2;
        if ((accumulator.a_active && a <= 0)
            || (accumulator.b_active && b <= 0))
            continue;
        if (accumulator.a_active && (uint32_t)a < clearance)
            clearance = (uint32_t)a;
        if (accumulator.b_active && (uint32_t)b < clearance)
            clearance = (uint32_t)b;
        if (clearance > best_clearance) {
            best_clearance = clearance;
            best_offset = (int8_t)offset;
        }
    }
    return (int8_t)-best_offset;
}

static int om_queue_topology_advert(OMMesh3 *m, uint32_t at_us);

void om_init(OMMesh3 *m, uint32_t local25, const OMMesh3Clock *clock, void *clock_ctx)
{
    memset(m, 0, sizeof *m);
    m->local25 = local25;
    if (clock)
        m->clock = *clock;
    m->clock_ctx = clock_ctx;
    m->capabilities = OM_CAP_AUDIO_ORIGINATE | OM_CAP_AUDIO_RELAY
        | OM_CAP_LINK_ED_RESPONSE | OM_CAP_TYPE2_ADVERTISE;
    m->advert_count = MESH3_ADVERT_PERIOD_TICKS;
    m->us_per_byte = OM_PHY_AIRTIME_US_PER_BYTE_2MBIT;
}

int om_rx_frame_with_metadata(
    OMMesh3 *m,
    const OMMesh3Key *key_state,
    const uint8_t *frame,
    size_t frame_len,
    uint32_t rx_time_us,
    const OMMesh3RxMetadata *metadata,
    OMMesh3AudioOut *heard
) {
    OMMesh3Admit admit;
    OMMesh3Header hdr;
    OMMesh3In in;
    int rc;

    if (!m || !frame)
        return OM_MESH3_ERR_ARG;
    memset(&admit, 0, sizeof admit);
    admit.local25 = m->local25;
    admit.replay_admit = m->replay_admit;
    if (frame_len > MESH3_OUTER_HEADER_SIZE) {
        OMMesh3Peer *p;
        rc = om_header_decode(frame, &hdr);
        if (rc != OM_MESH3_OK)
            return rc;
        p = find_peer(m, hdr.origin25);
        if (p && p->rx_bits) {
            admit.known_origin = 1;
            admit.last_position = p->last_position;
        }
    }
    rc = om_rx_admit(frame, frame_len, &admit, &hdr);
    if (rc != OM_MESH3_OK)
        return rc;

    memset(&in, 0, sizeof in);
    in.hdr = hdr;
    in.rx_time_us = rx_time_us;
    if (metadata) in.metadata = *metadata;
    switch (hdr.type) {
    case MESH_PACKET_AUDIO_ORIGIN:
    case MESH_PACKET_AUDIO_RELAY: {
        uint8_t plain[MESH3_PROTECTED_FRAME_SIZE];
        if (!key_state)
            return OM_MESH3_ERR_ARG;
        if (frame_len != MESH3_PROTECTED_FRAME_SIZE)
            return OM_MESH3_ERR_LENGTH;
        memcpy(plain, frame, sizeof plain);
        rc = om_unprotect_audio(key_state, plain);
        if (rc != OM_MESH3_OK)
            return rc;
        in.counter23 = frame_prefix24(plain) & MESH3_RECORD_COUNTER_MASK;
        in.body = plain + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE;
        in.body_len = MESH3_PAYLOAD_SIZE;
        return om_rx(m, &in, heard);
    }
    case MESH_PACKET_TOPOLOGY_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE:
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
    case MESH_PACKET_LINK_ED_REQUEST:
    case MESH_PACKET_LINK_ED_RESPONSE:
        in.body = frame + MESH3_OUTER_HEADER_SIZE;
        in.body_len = hdr.body_length;
        return om_rx(m, &in, heard);
    default:
        return OM_MESH3_ERR_TYPE;
    }
}

int om_rx_frame(
    OMMesh3 *m, const OMMesh3Key *key_state, const uint8_t *frame, size_t frame_len,
    uint32_t rx_time_us, OMMesh3AudioOut *heard
) {
    return om_rx_frame_with_metadata(m, key_state, frame, frame_len, rx_time_us,
                                           NULL, heard);
}

int om_rx(OMMesh3 *m, const OMMesh3In *in, OMMesh3AudioOut *heard)
{
    if (!m || !in)
        return OM_MESH3_ERR_ARG;
    switch (in->hdr.type) {
    case MESH_PACKET_AUDIO_ORIGIN:
    case MESH_PACKET_AUDIO_RELAY:
        return rx_audio(m, in, heard);
    case MESH_PACKET_TOPOLOGY_ADVERTISEMENT:
        return rx_topo(m, in);
    case MESH_PACKET_LINK_ED_REQUEST:
        return rx_ed(m, in);
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE:
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
    case MESH_PACKET_LINK_ED_RESPONSE:
        return OM_MESH3_OK;
    default:
        return OM_MESH3_ERR_TYPE;
    }
}

int om_tx_audio_at(OMMesh3 *m, const uint8_t payload[MESH3_PAYLOAD_SIZE],
                         uint32_t origin_us)
{
    OMMesh3Tx tx;
    uint32_t target;
    uint32_t counter23;
    int status;

    if (!m || !payload)
        return OM_MESH3_ERR_ARG;
    if (!(m->capabilities & OM_CAP_AUDIO_ORIGINATE))
        return OM_ERR_DISABLED;
    if (!queue_has_space(m))
        return OM_MESH3_ERR_FULL;
    target = select_target(m);
    memset(&tx, 0, sizeof tx);
    tx.kind = MESH_PACKET_AUDIO_ORIGIN;
    local_hdr(
        m, &tx.hdr, MESH_PACKET_AUDIO_ORIGIN, 0, target, MESH3_PROTECTED_BODY_SIZE,
        target == MESH3_BROADCAST_COMPRESSED_NODE_ID
    );
    counter23 = (m->tx_counter23 + 1) & MESH3_RECORD_COUNTER_MASK;
    tx.counter23 = counter23;
    memcpy(tx.payload, payload, MESH3_PAYLOAD_SIZE);
    tx.origin_us = origin_us;
    status = enqueue(m, &tx, now_us(m), 0, origin_us);
    if (status == OM_MESH3_OK)
        m->tx_counter23 = counter23;
    return status;
}

int om_tx_audio(OMMesh3 *m, const uint8_t payload[MESH3_PAYLOAD_SIZE])
{
    return om_tx_audio_at(m, payload, now_us(m));
}

int om_tx_control(OMMesh3 *m, uint8_t type, uint32_t target,
                  const uint8_t control_body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES])
{
    OMMesh3Tx tx;
    OMMesh3Header header;
    uint8_t body_length;
    int rc;

    if (!m || !control_body || (target > UINT32_C(0x01ffffff)
                                && target != MESH3_BROADCAST_COMPRESSED_NODE_ID))
        return OM_MESH3_ERR_ARG;
    rc = om_mesh3_clear_control_body_length(type, &body_length);
    if (rc != OM_MESH3_OK)
        return rc;
    memset(&header, 0, sizeof header);
    header.flags = MESH3_FORMAT_FAMILY_ENCODED;
    if (target == MESH3_BROADCAST_COMPRESSED_NODE_ID)
        header.flags |= MESH3_OUTER_BROADCAST_FLAG;
    header.group_id = (type == MESH_PACKET_GROUP_ID_ADVERTISEMENT
                       || type == MESH_PACKET_GROUP_ID_RESPONSE)
        ? MESH3_WILDCARD_GROUP_ID : MESH_OPEN_MESH_SCOPE_ID;
    header.target25 = target;
    header.type = type;
    rc = om_mesh3_clear_control_header_valid(&header);
    if (rc != OM_MESH3_OK)
        return OM_MESH3_ERR_ARG;
    if (!queue_has_space(m))
        return OM_MESH3_ERR_FULL;
    memset(&tx, 0, sizeof tx);
    tx.kind = type;
    memcpy(tx.control_body, control_body, body_length);
    local_hdr(m, &tx.hdr, type, 0, target, body_length,
              target == MESH3_BROADCAST_COMPRESSED_NODE_ID);
    if (type == MESH_PACKET_GROUP_ID_ADVERTISEMENT
        || type == MESH_PACKET_GROUP_ID_RESPONSE)
        tx.hdr.group_id = MESH3_WILDCARD_GROUP_ID;
    return enqueue(m, &tx, now_us(m), 0, now_us(m));
}

void om_rx_tick(OMMesh3 *m)
{
    uint8_t i;

    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; i++) {
        OMMesh3Topo *topo = &m->topo[i];
        if (!topo->used || !topo->topology_valid)
            continue;
        if (topo->lifetime)
            topo->lifetime--;
        if (!topo->lifetime)
            clear_topo_slot(m, i);
        }
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++) {
        if (!m->peers[i].used)
            continue;
        if (m->peers[i].idle_ticks < 0xffff)
            m->peers[i].idle_ticks++;
    if (m->peers[i].idle_ticks >= MESH3_PEER_IDLE_TICKS)
            m->peers[i].used = 0;
    }
}

int om_topology_expire(OMMesh3 *m, uint32_t now_us)
{
    uint8_t i;
    int expired = 0;

    if (!m)
        return 0;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        if (!m->topo[i].used || topo_age_us(&m->topo[i], now_us) <= MESH3_TOPOLOGY_STALE_US)
            continue;
        clear_topo_slot(m, i);
        ++expired;
    }
    return expired;
}

void om_pcm_tick(OMMesh3 *m)
{
    om_rx_tick(m);
    if (!(m->capabilities & OM_CAP_TYPE2_ADVERTISE))
        return;
    m->advert_count--;
    if (m->advert_count == 3)
        m->advert_threshold = advert_threshold_recompute(m, now_us(m));
    if (m->advert_count <= m->advert_threshold) {
        m->advert_pending = 1;
        m->advert_threshold = 0;
        m->advert_count = MESH3_ADVERT_PERIOD_TICKS;
    }
    if (m->advert_pending)
        (void)om_queue_topology_advert(m, now_us(m));
}

static int om_queue_topology_advert(OMMesh3 *m, uint32_t at_us)
{
    OMMesh3Tx tx;

    if (!m || !m->advert_pending)
        return 0;
    if (!queue_has_space(m))
        return 0;
    memset(&tx, 0, sizeof tx);
    tx.kind = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    tx.id_count = collect_advert(m, tx.ids);
    local_hdr(
        m, &tx.hdr, MESH_PACKET_TOPOLOGY_ADVERTISEMENT, 0,
        MESH3_BROADCAST_COMPRESSED_NODE_ID,
        tx.id_count ? (uint8_t)(MESH3_TOPOLOGY_BODY_PREFIX_SIZE + 3 * tx.id_count) : 0,
        1
    );
    if (enqueue(m, &tx, at_us, 0, at_us) == OM_MESH3_OK) {
        ++m->topology_adverts_queued;
        m->advert_pending = 0;
        return 1;
    }
    return 0;
}

void om_presence_start(OMMesh3 *m, uint32_t at_us)
{
    if (!m || !(m->capabilities & OM_CAP_TYPE2_ADVERTISE))
        return;
    m->presence_prepare_us = at_us
        + MESH3_ADVERT_PHASE_US - MESH3_ADVERT_NOMINAL_LEAD_US;
    m->presence_send_us = 0;
    m->presence_schedule_active = 1;
    m->presence_prepared = 0;
    m->advert_pending = 0;
    m->advert_threshold = 0;
}

uint32_t om_presence_next_deadline(const OMMesh3 *m)
{
    if (!m || !m->presence_schedule_active)
        return 0;
    return m->presence_prepared ? m->presence_send_us : m->presence_prepare_us;
}

void om_presence_step(OMMesh3 *m, uint32_t at_us)
{
    uint32_t deadline;

    if (!m || !m->presence_schedule_active)
        return;
    deadline = om_presence_next_deadline(m);
    if ((int32_t)(at_us - deadline) < 0)
        return;
    if (!m->presence_prepared) {
        /* Choose the advertisement offset 60 ms before nominal time
         * from the seven fixed 20-ms slots. */
        int8_t offset;
        m->advert_threshold = advert_threshold_recompute(m, at_us);
        offset = (int8_t)-m->advert_threshold;
        m->presence_send_us = at_us
            + (uint32_t)(offset + MESH3_ADVERT_MAX_SLOT_OFFSET)
                * MESH3_ADVERT_SLOT_SPACING_US;
        m->presence_prepared = 1;
        if ((int32_t)(at_us - m->presence_send_us) < 0)
            return;
    }
    m->advert_pending = 1;
    (void)om_queue_topology_advert(m, at_us);
    m->advert_threshold = 0;
    m->presence_prepare_us += MESH3_ADVERT_PHASE_US;
    m->presence_prepared = 0;
}

int om_poll_tx(OMMesh3 *m, OMMesh3Tx *out)
{
    uint8_t i, pick = 0xff;
    uint32_t t;
    if (!m || !out)
        return 0;
    t = now_us(m);
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; i++) {
        OMMesh3Qent *q = &m->q[i];
        if (!q->used || !hop1_contention_ready(m, q, t))
            continue;
        if (pick == 0xff
            || (int32_t)(q->ready_us - m->q[pick].ready_us) < 0
            || (q->ready_us == m->q[pick].ready_us
                && ((int32_t)(q->enqueue_us - m->q[pick].enqueue_us) < 0
                    || (q->enqueue_us == m->q[pick].enqueue_us && i < pick)))) {
            pick = i;
        }
    }
    if (pick == 0xff)
        return 0;
    *out = m->q[pick].tx;
    out->origin_us = m->q[pick].origin_us;
    out->hdr.transmit_age_10us = om_transmit_age(t - m->q[pick].origin_us);
    if (out->kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT)
        ++m->topology_adverts_polled;
    m->q[pick].used = 0;
    return 1;
}
