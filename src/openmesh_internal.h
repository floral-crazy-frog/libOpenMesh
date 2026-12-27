/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#ifndef OPENMESH_INTERNAL_H
#define OPENMESH_INTERNAL_H

#include <openmesh/openmesh.h>

/*
 * OpenMesh Protocol Version 3.0 session: structs in, tables, decisions, structs out.
 * No SPI, no radio registers, no listen-only mode. Host supplies time/random
 * and serializes OMMesh3Tx with the codec at the radio edge.
 */

enum {
    OM_MESH3_TX_QUEUE_CAP = 10,
    /* Local observation bound; each transmitted wire record still has 19 IDs. */
    OM_MESH3_TOPOLOGY_CAPACITY = OM_TOPOLOGY_MAX_NODES,
};

struct OMMesh3Key {
    uint8_t round_keys[176];
};

_Static_assert(sizeof(struct OMMesh3Key) <= OM_MESH3_KEY_STORAGE_BYTES,
               "OMMesh3KeyStorage is too small for expanded AES key state");

int om_mesh3_key_expand(struct OMMesh3Key *key, const uint8_t raw_key[16]);

typedef struct OMMesh3Clock {
    uint32_t (*now_us)(void *ctx);
    uint32_t (*rand)(void *ctx);
} OMMesh3Clock;

/* Per-frame radio observation; an absent measurement differs from valid ED=0.
 * ED is the raw PHY energy-detection byte, not dBm or LQI. */
typedef struct OMMesh3RxMetadata {
    uint8_t ed;
    uint8_t ed_valid;
} OMMesh3RxMetadata;

typedef struct OMMesh3In {
    OMMesh3Header hdr;
    uint32_t counter23;
    uint32_t rx_time_us;
    const uint8_t *body;
    uint8_t body_len;
    OMMesh3RxMetadata metadata;
} OMMesh3In;

typedef struct OMMesh3AudioOut {
    uint32_t origin25;
    uint32_t position;
    uint32_t origin_us;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
} OMMesh3AudioOut;

typedef struct OMMesh3Tx {
    uint8_t kind;
    OMMesh3Header hdr;
    uint32_t counter23;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS];
    uint8_t id_count;
    union {
        uint8_t control_body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES];
        uint8_t ed;
    };
    /* Capture/receive origin used for transmit-age computation; wire codecs
     * deliberately ignore this host-only field. */
    uint32_t origin_us;
} OMMesh3Tx;

typedef struct OMMesh3Topo {
    uint8_t used;
    uint8_t topology_valid;
    uint32_t origin25;
    uint32_t last_direct_us;
    uint32_t last_indirect_us;
    uint32_t last_topology_us;
    int8_t last_rssi_dbm;
    uint8_t rssi_valid;
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS];
    uint8_t id_count;
    uint8_t last_seq;
    uint32_t history;
    uint16_t lifetime;
    uint32_t origin_us;
    uint32_t direct_origin_us;
    uint8_t phase_valid;
} OMMesh3Topo;

/* Directional clearance pair around a local Type-2 advertisement phase.
 * These are private planner values, never fields of an on-air packet. */
typedef struct OMTopologyClusterSides {
    uint32_t a_us;
    uint32_t b_us;
} OMTopologyClusterSides;

typedef struct OMMesh3Peer {
    uint8_t used;
    uint32_t origin25;
    uint32_t last_position;
    uint32_t rx_bits;
    uint32_t origin_us;
    uint16_t idle_ticks;
    uint8_t fallback;
} OMMesh3Peer;

/* Relay policy is protocol data, not a radio or firmware dependency. */
typedef struct OMRelayPolicy {
    uint8_t quality_window;
    uint8_t fallback_budget;
    uint8_t hop_limit;
} OMRelayPolicy;

/* The return value states both whether to relay and why the fallback state
 * changes.  Callers reset their fallback counter for QUALIFIED and decrement
 * it for FALLBACK; NO leaves it unchanged. */
typedef enum OMRelayDecision {
    OM_RELAY_NO = 0,
    OM_RELAY_YES_QUALIFIED,
    OM_RELAY_YES_FALLBACK
} OMRelayDecision;

/* A caller-owned, read-only topology-record view. Each node's ids[] is the
 * advertised list for that record origin. node_capacity spans the local
 * observation table, whose rows each retain at most nineteen wire IDs. */
typedef struct OMRelayInput {
    const OMRelayPolicy *policy;
    const OMMesh3Topo *nodes;
    uint8_t node_capacity;
    uint8_t topology_count;
    const OMMesh3Header *packet;
    uint32_t rx_quality_bits;
    uint8_t fallback;
} OMRelayInput;

typedef struct OMMesh3Qent {
    uint8_t used;
    uint8_t delay_meta;
    /* All timestamp comparisons are modulo uint32_t and valid for spans
     * strictly below half the 32-bit range (about 35m47s); queue entries
     * must therefore be consumed within that lifetime. */
    uint32_t enqueue_us;
    uint32_t ready_us;
    uint32_t origin_us;
    OMMesh3Tx tx;
} OMMesh3Qent;

typedef struct OMMesh3 {
    uint32_t local25;
    uint32_t capabilities;
    uint8_t tx_seq;
    uint32_t tx_counter23;
    /* Type-2 diagnostics separate the scheduler hand-off from RF outcomes.
     * The RF adapter updates the latter before this session is snapshotted. */
    uint32_t topology_adverts_queued;
    uint32_t topology_adverts_polled;
    uint32_t topology_adverts_tx_ok;
    uint32_t topology_adverts_tx_busy;
    uint32_t topology_adverts_tx_error;
    /* Snapshot of the most recent Type-2 payload accepted by the RF chip.
     * It is intentionally updated only after RF233_TX_OK. */
    uint8_t topology_advert_last_count;
    uint32_t topology_advert_last_ids[MESH3_TOPOLOGY_MAX_IDS];
    int16_t advert_count;
    int8_t advert_threshold;
    uint8_t advert_pending;
    /* Audio PCM and Presence-only Type-2 scheduling have separate clocks.
     * The latter stores absolute modulo-uint32 microsecond deadlines. */
    uint32_t presence_prepare_us;
    uint32_t presence_send_us;
    uint8_t presence_schedule_active;
    uint8_t presence_prepared;
    /* Number of entries with topology_valid set. */
    uint8_t topo_count;
    /* Monotonic marker for node or edge membership changes. Observation
     * timestamps and signal-strength refreshes deliberately do not change it. */
    uint32_t topology_generation;
    uint8_t us_per_byte;
    uint8_t replay_admit;
    OMMesh3Topo topo[OM_MESH3_TOPOLOGY_CAPACITY];
    OMMesh3Peer peers[MESH_AUDIO_PEER_RECORDS];
    OMMesh3Qent q[OM_MESH3_TX_QUEUE_CAP];
    OMMesh3Clock clock;
    void *clock_ctx;
} OMMesh3;

void om_init(OMMesh3 *m, uint32_t local25, const OMMesh3Clock *clock, void *clock_ctx);
/* Return nonzero unless every retained topology origin is directly covered by
 * the audio origin or its previous hop. An empty or inconsistent observation
 * table is deliberately conservative and still requires relay consideration. */
int om_topology_requires_relay(const OMMesh3Topo *nodes, uint8_t node_capacity,
                               uint8_t topology_count, uint32_t origin25,
                               uint32_t previous_hop25);
/* Decide whether one received OpenMesh Protocol Version 3.0 audio packet should be repeated.  This
 * function neither updates node state nor creates a TX frame. */
OMRelayDecision om_should_relay(const OMRelayInput *input);
/*
 * RF-facing ingress. Validates the complete OpenMesh Protocol Version 3.0 frame before handing
 * decoded bytes to om_rx(); the caller-owned RF buffer is not modified.
 */
int om_rx_frame(
    OMMesh3 *m,
    const OMMesh3Key *key,
    const uint8_t *frame,
    size_t frame_len,
    uint32_t rx_time_us,
    OMMesh3AudioOut *heard
);
/* Same validation as rx_frame; measurement is copied before processing.
 * NULL metadata means unavailable, so LINK_ED requests cannot be answered. */
int om_rx_frame_with_metadata(
    OMMesh3 *m, const OMMesh3Key *key, const uint8_t *frame, size_t frame_len,
    uint32_t rx_time_us, const OMMesh3RxMetadata *metadata, OMMesh3AudioOut *heard
);
int om_mesh3_clear_control_body_length(uint8_t type, uint8_t *out);
int om_mesh3_clear_control_header_valid(const OMMesh3Header *header);
/* Trusted decoded-data ingress; RF adapters must use om_rx_frame(). Audio
 * with local origin or previous hop returns ERR_SELF without modifying the
 * session or heard output, creating a peer, or offering Relay work. */
int om_rx(OMMesh3 *m, const OMMesh3In *in, OMMesh3AudioOut *heard);
int om_tx_audio(OMMesh3 *m, const uint8_t payload[MESH3_PAYLOAD_SIZE]);
/* Remove local topology observations older than 60 seconds; no TX occurs. */
int om_topology_expire(OMMesh3 *m, uint32_t now_us);

/* Resolve one <=250-us topology cluster. The local key (low 24 bits, then
 * family bit) precedes the candidate key to retain directional side A;
 * otherwise it retains B. */
OMTopologyClusterSides om_topology_cluster_fold(
    uint32_t local25,
    uint32_t candidate25,
    uint32_t side_a_us,
    uint32_t side_b_us
);
int om_tx_audio_at(OMMesh3 *m, const uint8_t payload[MESH3_PAYLOAD_SIZE],
                         uint32_t origin_us);
int om_tx_control(OMMesh3 *m, uint8_t type, uint32_t target,
                  const uint8_t control_body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES]);
/* Age receive-only peer and topology state without scheduling any TX. */
void om_rx_tick(OMMesh3 *m);
void om_pcm_tick(OMMesh3 *m);
/* Type-2 scheduler.  It keeps the specified 1.2-s phase and
 * seven 20-ms slots but deliberately does not call om_rx_tick(). */
void om_presence_start(OMMesh3 *m, uint32_t now_us);
uint32_t om_presence_next_deadline(const OMMesh3 *m);
void om_presence_step(OMMesh3 *m, uint32_t now_us);
int om_poll_tx(OMMesh3 *m, OMMesh3Tx *out);
int om_tx_encode(const OMMesh3Tx *tx, const OMMesh3Key *key,
                 uint8_t *psdu, size_t capacity, size_t *written);

typedef struct OMMesh {
    OMMesh3 session;
    OMMesh3Key key;
} OMMesh;

#endif
