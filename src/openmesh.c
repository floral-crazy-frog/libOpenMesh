/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "openmesh_internal.h"
#include "openmesh_contract.h"
#include <string.h>

_Static_assert(sizeof(OMMesh) <= OM_MESH_STORAGE_BYTES,
               "OMMeshStorage is too small for the private session state");

const char *om_version(void)
{
    return "1.0";
}

OMStatus om_mesh_init(OMMeshStorage *storage, const OMConfig *config,
                      OMMesh **out)
{
    OMMesh *mesh;
    OMMesh3Clock clock;
    OMStatus status;

    assert(storage && config && out && config->key);
    if (!storage || !config || !out || config->protocol != OM_PROTOCOL_MESH3
        || !config->key || config->key_length != 16)
        return OM_ERR_ARG;

    memset(storage, 0, sizeof *storage);
    mesh = (OMMesh *)storage;
    status = om_mesh3_key_expand(&mesh->key, config->key);
    if (status != OM_OK)
        return status;
    clock.now_us = config->clock.now_us;
    clock.rand = config->clock.random_u32;
    om_init(&mesh->session, config->local_node, &clock, config->clock.ctx);
    mesh->session.capabilities = config->capabilities;
    *out = mesh;
    return OM_OK;
}

OMStatus om_mesh_receive_psdu(OMMesh *mesh, const uint8_t *psdu,
                              size_t psdu_length, uint32_t received_us,
                              const OMRxMetadata *metadata,
                              OMReceiveEvent *event)
{
    OMMesh3RxMetadata received_metadata = {0};
    OMMesh3AudioOut heard;
    OMMesh3Header header;
    size_t record_length;
    uint32_t prior_generation;
    OMStatus status;

    assert(mesh && psdu);
    if (!mesh || !psdu)
        return OM_ERR_ARG;
    status = om_psdu_unwrap(psdu, psdu_length, &record_length);
    if (status != OM_OK)
        return status;
    if (metadata) {
        received_metadata.ed = metadata->ed;
        received_metadata.ed_valid = metadata->ed_valid;
    }
    prior_generation = mesh->session.topology_generation;
    memset(&heard, 0, sizeof heard);
    status = om_rx_frame_with_metadata(&mesh->session, &mesh->key, psdu,
                                       record_length, received_us,
                                       metadata ? &received_metadata : NULL,
                                       &heard);
    if (status != OM_OK)
        return status;
    if (!event)
        return OM_OK;
    memset(event, 0, sizeof *event);
    status = om_header_decode(psdu, &header);
    if (status != OM_OK)
        return status;
    if (header.type == MESH_PACKET_AUDIO_ORIGIN
        || header.type == MESH_PACKET_AUDIO_RELAY) {
        event->kind = OM_RECEIVE_AUDIO;
        event->audio.origin_node = heard.origin25;
        event->audio.position = heard.position;
        event->audio.origin_us = heard.origin_us;
        memcpy(event->audio.payload, heard.payload, sizeof event->audio.payload);
    } else if (header.type == MESH_PACKET_TOPOLOGY_ADVERTISEMENT
               && mesh->session.topology_generation != prior_generation) {
        event->kind = OM_RECEIVE_TOPOLOGY;
        event->topology_generation = mesh->session.topology_generation;
    } else if (header.type == MESH_PACKET_GROUP_ID_ADVERTISEMENT
               || header.type == MESH_PACKET_GROUP_ID_RESPONSE
               || header.type == MESH_PACKET_DEVICE_ADDRESS_REQUEST
               || header.type == MESH_PACKET_DEVICE_ADDRESS_RESPONSE
               || header.type == MESH_PACKET_LINK_ED_REQUEST
               || header.type == MESH_PACKET_LINK_ED_RESPONSE) {
        event->kind = OM_RECEIVE_CONTROL;
        event->control.header = header;
        memcpy(event->control.body, psdu + MESH3_OUTER_HEADER_SIZE,
               header.body_length);
    }
    return OM_OK;
}

OMStatus om_mesh_submit_audio(OMMesh *mesh,
                              const uint8_t payload[MESH3_PAYLOAD_SIZE],
                              uint32_t origin_us)
{
    assert(mesh && payload);
    if (!mesh || !payload)
        return OM_ERR_ARG;
    return om_tx_audio_at(&mesh->session, payload, origin_us);
}

OMStatus om_mesh_submit_control(OMMesh *mesh, const OMControlTx *control)
{
    assert(mesh && control);
    if (!mesh || !control)
        return OM_ERR_ARG;
    return om_tx_control(&mesh->session, control->type, control->target_node,
                         control->body);
}

void om_mesh_discard_local_audio(OMMesh *mesh)
{
    uint8_t i;

    if (!mesh)
        return;
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; ++i) {
        OMMesh3Qent *entry = &mesh->session.q[i];

        if (entry->used && entry->tx.kind == MESH_PACKET_AUDIO_ORIGIN)
            memset(entry, 0, sizeof *entry);
    }
}

void om_mesh_clear_tx(OMMesh *mesh)
{
    if (mesh)
        memset(mesh->session.q, 0, sizeof mesh->session.q);
}

bool om_mesh_take_tx(OMMesh *mesh, OMTx *out)
{
    OMMesh3Tx pending;

    if (!mesh || !out || !om_poll_tx(&mesh->session, &pending))
        return false;
    out->kind = pending.kind;
    out->header = pending.hdr;
    out->counter23 = pending.counter23;
    memcpy(out->payload, pending.payload, sizeof out->payload);
    memcpy(out->ids, pending.ids, sizeof out->ids);
    out->id_count = pending.id_count;
    memcpy(out->control_body, pending.control_body, sizeof out->control_body);
    out->origin_us = pending.origin_us;
    return true;
}

OMStatus om_mesh_encode_tx(OMMesh *mesh, const OMTx *tx, uint8_t *psdu,
                           size_t capacity, size_t *written)
{
    OMMesh3Tx pending;

    assert(mesh && tx && psdu && written);
    if (!mesh || !tx)
        return OM_ERR_ARG;
    memset(&pending, 0, sizeof pending);
    pending.kind = tx->kind;
    pending.hdr = tx->header;
    pending.counter23 = tx->counter23;
    memcpy(pending.payload, tx->payload, sizeof pending.payload);
    memcpy(pending.ids, tx->ids, sizeof pending.ids);
    pending.id_count = tx->id_count;
    memcpy(pending.control_body, tx->control_body, sizeof pending.control_body);
    pending.origin_us = tx->origin_us;
    return om_tx_encode(&pending, &mesh->key, psdu, capacity, written);
}

void om_mesh_report_tx(OMMesh *mesh, const OMTx *tx, OMTxOutcome outcome)
{
    if (!mesh || !tx || tx->kind != MESH_PACKET_TOPOLOGY_ADVERTISEMENT)
        return;
    switch (outcome) {
    case OM_TX_ACCEPTED:
        ++mesh->session.topology_adverts_tx_ok;
        mesh->session.topology_advert_last_count = tx->id_count;
        memset(mesh->session.topology_advert_last_ids, 0,
               sizeof mesh->session.topology_advert_last_ids);
        memcpy(mesh->session.topology_advert_last_ids, tx->ids,
               tx->id_count * sizeof tx->ids[0]);
        break;
    case OM_TX_BUSY:
        ++mesh->session.topology_adverts_tx_busy;
        break;
    case OM_TX_ERROR:
        ++mesh->session.topology_adverts_tx_error;
        break;
    }
}

OMStatus om_mesh_set_airtime_us_per_byte(OMMesh *mesh, uint8_t us_per_byte)
{
    assert(mesh);
    if (!mesh || (us_per_byte != OM_PHY_AIRTIME_US_PER_BYTE_2MBIT
                  && us_per_byte != OM_PHY_AIRTIME_US_PER_BYTE_1MBIT))
        return OM_ERR_ARG;
    mesh->session.us_per_byte = us_per_byte;
    return OM_OK;
}

void om_mesh_reset(OMMesh *mesh)
{
    OMMesh3Clock clock;
    uint32_t local_node;
    uint32_t capabilities;
    uint32_t tx_counter23;
    uint8_t tx_sequence;
    uint8_t replay_admit;
    void *clock_ctx;

    assert(mesh);
    if (!mesh)
        return;
    local_node = mesh->session.local25;
    capabilities = mesh->session.capabilities;
    tx_counter23 = mesh->session.tx_counter23;
    tx_sequence = mesh->session.tx_seq;
    replay_admit = mesh->session.replay_admit;
    clock = mesh->session.clock;
    clock_ctx = mesh->session.clock_ctx;
    om_init(&mesh->session, local_node, &clock, clock_ctx);
    mesh->session.capabilities = capabilities;
    mesh->session.tx_counter23 = tx_counter23;
    mesh->session.tx_seq = tx_sequence;
    mesh->session.replay_admit = replay_admit;
}

void om_mesh_set_replay_admit(OMMesh *mesh, bool enable)
{
    assert(mesh);
    if (mesh)
        mesh->session.replay_admit = enable ? 1u : 0u;
}

void om_mesh_receive_tick(OMMesh *mesh)
{
    assert(mesh);
    if (mesh)
        om_rx_tick(&mesh->session);
}

void om_mesh_tick_20ms(OMMesh *mesh)
{
    assert(mesh);
    if (mesh)
        om_pcm_tick(&mesh->session);
}

void om_mesh_advert_start(OMMesh *mesh, uint32_t now_us)
{
    assert(mesh);
    if (mesh)
        om_presence_start(&mesh->session, now_us);
}

uint32_t om_mesh_next_deadline(const OMMesh *mesh)
{
    return mesh ? om_presence_next_deadline(&mesh->session) : 0;
}

void om_mesh_advance(OMMesh *mesh, uint32_t now_us)
{
    assert(mesh);
    if (mesh)
        om_presence_step(&mesh->session, now_us);
}

size_t om_mesh_copy_topology(const OMMesh *mesh, OMTopologyNode *nodes,
                             size_t capacity, uint32_t *generation)
{
    size_t count = 0;
    uint8_t i;

    assert(mesh && (nodes || capacity == 0));
    if (generation)
        *generation = mesh ? mesh->session.topology_generation : 0;
    if (!mesh)
        return 0;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *source = &mesh->session.topo[i];
        OMTopologyNode *target;

        if (!source->used)
            continue;
        if (nodes && count < capacity) {
            target = &nodes[count];
            memset(target, 0, sizeof *target);
            target->node_id = source->origin25;
            target->topology_valid = source->topology_valid;
            target->direct_seen_us = source->last_direct_us;
            target->indirect_seen_us = source->last_indirect_us;
            target->topology_seen_us = source->last_topology_us;
            target->rssi_dbm = source->last_rssi_dbm;
            target->rssi_valid = source->rssi_valid;
            memcpy(target->neighbors, source->ids, sizeof target->neighbors);
            target->neighbor_count = source->id_count;
            target->reception_history = source->history;
            target->lifetime_ticks = source->lifetime;
            target->origin_us = source->origin_us;
            target->direct_origin_us = source->direct_origin_us;
            target->phase_valid = source->phase_valid;
        }
        ++count;
    }
    return count;
}

size_t om_mesh_copy_topology_ids(const OMMesh *mesh, uint32_t *ids,
                                 size_t capacity)
{
    size_t count = 0;

    assert(ids || capacity == 0);
    if (!mesh)
        return 0;
    for (size_t i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *source = &mesh->session.topo[i];

        if (!source->used || !source->topology_valid)
            continue;
        if (ids && capacity) {
            const uint32_t id = source->origin25;
            size_t at = count < capacity ? count : capacity - 1;

            if (count < capacity || id < ids[at]) {
                while (at && ids[at - 1] > id) {
                    ids[at] = ids[at - 1];
                    --at;
                }
                ids[at] = id;
            }
        }
        ++count;
    }
    return count;
}

bool om_mesh_strongest_direct_node(const OMMesh *mesh, uint32_t *node_id)
{
    const OMMesh3Topo *best = NULL;

    assert(mesh && node_id);
    if (!mesh || !node_id)
        return false;
    for (size_t i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        const OMMesh3Topo *candidate = &mesh->session.topo[i];

        if (!candidate->used || !candidate->last_direct_us || !candidate->rssi_valid)
            continue;
        if (!best || candidate->last_rssi_dbm > best->last_rssi_dbm
            || (candidate->last_rssi_dbm == best->last_rssi_dbm
                && candidate->origin25 < best->origin25))
            best = candidate;
    }
    if (!best)
        return false;
    *node_id = best->origin25;
    return true;
}

void om_mesh_get_stats(const OMMesh *mesh, OMMeshStats *out)
{
    uint8_t i;

    if (!out)
        return;
    memset(out, 0, sizeof *out);
    if (!mesh)
        return;
    out->topology_generation = mesh->session.topology_generation;
    out->topology_advertisement_count = mesh->session.topo_count;
    out->topology_adverts_queued = mesh->session.topology_adverts_queued;
    out->topology_adverts_polled = mesh->session.topology_adverts_polled;
    out->topology_adverts_tx_ok = mesh->session.topology_adverts_tx_ok;
    out->topology_adverts_tx_busy = mesh->session.topology_adverts_tx_busy;
    out->topology_adverts_tx_error = mesh->session.topology_adverts_tx_error;
    out->last_topology_advertisement_count = mesh->session.topology_advert_last_count;
    memcpy(out->last_topology_advertisement_ids,
           mesh->session.topology_advert_last_ids,
           sizeof out->last_topology_advertisement_ids);
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i)
        if (mesh->session.topo[i].used)
            ++out->topology_node_count;
}
