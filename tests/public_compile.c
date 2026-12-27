/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include <openmesh/openmesh.h>

#include <stdint.h>
#include <string.h>

static uint32_t clock_now;

enum {
    OM_EXPECTED_LOCAL_OBSERVATION_NODES = 64
};

_Static_assert(sizeof(OMTopologyNode) == 112,
               "topology snapshots must fit the internal DRAM budget");

static uint32_t test_now_us(void *ctx)
{
    (void)ctx;
    return clock_now;
}

static int build_link_ed_request(const OMMesh3Header *header,
                                 uint8_t *psdu, size_t *psdu_length)
{
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    uint16_t crc;
    uint16_t fcs;

    if (om_header_encode(header, raw) != OM_MESH3_OK)
        return 0;
    *psdu_length = MESH3_OUTER_HEADER_SIZE + MESH3_OUTER_CRC_SIZE
        + MESH_PHY_FCS_SIZE;
    crc = om_crc16_xmodem(raw, MESH3_OUTER_HEADER_SIZE);
    memcpy(psdu, raw, MESH3_OUTER_HEADER_SIZE);
    psdu[MESH3_OUTER_HEADER_SIZE] = (uint8_t)crc;
    psdu[MESH3_OUTER_HEADER_SIZE + 1] = (uint8_t)(crc >> 8);
    fcs = om_phy_fcs(psdu, MESH3_OUTER_HEADER_SIZE + MESH3_OUTER_CRC_SIZE);
    psdu[*psdu_length - 2] = (uint8_t)fcs;
    psdu[*psdu_length - 1] = (uint8_t)(fcs >> 8);
    return 1;
}

static int build_topology_advertisement(
    uint32_t origin, const uint32_t *neighbors, uint8_t neighbor_count,
    uint8_t *psdu, size_t *psdu_length)
{
    OMMesh3Header header = {
        .flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG,
        .origin25 = origin,
        .previous_hop25 = origin,
        .target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID,
        .type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT,
        .sequence = 3,
    };
    uint8_t body[MESH3_TOPOLOGY_BODY_PREFIX_SIZE + 3 * MESH3_TOPOLOGY_MAX_IDS];
    uint8_t body_length;
    uint16_t crc;
    uint16_t fcs;

    if (om_topology_build(neighbors, neighbor_count, body, &body_length) != OM_MESH3_OK)
        return 0;
    header.body_length = body_length;
    if (om_header_encode(&header, psdu) != OM_MESH3_OK)
        return 0;
    memcpy(psdu + MESH3_OUTER_HEADER_SIZE, body, body_length);
    *psdu_length = MESH3_OUTER_HEADER_SIZE + body_length
        + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE;
    crc = om_crc16_xmodem(psdu, MESH3_OUTER_HEADER_SIZE + body_length);
    psdu[MESH3_OUTER_HEADER_SIZE + body_length] = (uint8_t)crc;
    psdu[MESH3_OUTER_HEADER_SIZE + body_length + 1] = (uint8_t)(crc >> 8);
    fcs = om_phy_fcs(psdu, MESH3_OUTER_HEADER_SIZE + body_length + MESH3_OUTER_CRC_SIZE);
    psdu[*psdu_length - 2] = (uint8_t)fcs;
    psdu[*psdu_length - 1] = (uint8_t)(fcs >> 8);
    return 1;
}

int main(void)
{
    static const uint8_t message[] = "123456789";
    static const uint8_t key_a[16] = {1};
    static const uint8_t key_b[16] = {2};
    OMMeshStorage storage_a;
    OMMeshStorage storage_b;
    OMMeshStorage storage_c;
    OMMeshStorage storage_d;
    OMMeshStorage storage_e;
    OMMeshStorage storage_f;
    OMMesh *mesh_a = 0;
    OMMesh *mesh_b = 0;
    OMMesh *mesh_c = 0;
    OMMesh *mesh_d = 0;
    OMMesh *mesh_e = 0;
    OMMesh *mesh_f = 0;
    OMMesh3KeyStorage offline_key_storage;
    OMMesh3Key *offline_key = 0;
    OMMesh3ScanStorage scan_storage;
    OMMesh3Scan *scan = 0;
    OMTx tx;
    OMControlTx control = {
        .type = MESH_PACKET_DEVICE_ADDRESS_REQUEST,
        .target_node = MESH3_BROADCAST_COMPRESSED_NODE_ID,
    };
    OMReceiveEvent event;
    OMRxMetadata ed_metadata = {.ed = 55, .ed_valid = true};
    OMTopologyNode nodes[OM_TOPOLOGY_MAX_NODES];
    uint32_t topology_ids[OM_TOPOLOGY_MAX_NODES];
    OMMeshStats stats;
    uint32_t advertised_neighbors[] = {0x00010203, 0x00040506};
    uint8_t audio[MESH3_PAYLOAD_SIZE] = {0};
    unsigned i;
    uint8_t psdu[MESH3_PROTECTED_FRAME_SIZE + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE];
    size_t psdu_length;
    OMConfig config_a = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x00123456,
        .key = key_a,
        .key_length = sizeof key_a,
    };

    if (OM_ERR_FULL != OM_MESH3_ERR_FULL)
        return 1;
    OMConfig config_b = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x00123457,
        .capabilities = OM_CAP_AUDIO_ORIGINATE,
        .key = key_b,
        .key_length = sizeof key_b,
    };
    OMConfig config_c = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x00123458,
        .capabilities = OM_CAP_TYPE2_ADVERTISE,
        .clock = {.now_us = test_now_us},
        .key = key_b,
        .key_length = sizeof key_b,
    };
    OMConfig config_d = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x00123459,
        .capabilities = OM_CAP_LINK_ED_RESPONSE,
        .key = key_b,
        .key_length = sizeof key_b,
    };
    OMConfig config_e = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x0012345a,
        .capabilities = OM_CAP_AUDIO_RELAY,
        .clock = {.now_us = test_now_us},
        .key = key_b,
        .key_length = sizeof key_b,
    };
    OMConfig config_f = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0x0012345b,
        .clock = {.now_us = test_now_us},
        .key = key_b,
        .key_length = sizeof key_b,
    };
    OMMesh3Header header = {
        .flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG,
        .origin25 = 0x00123456,
        .previous_hop25 = 0x00123456,
        .target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID,
        .body_length = 0,
        .hop = 0,
        .type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT,
        .sequence = 1,
    };
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    uint8_t encrypted_block[MESH3_AES_INPUT_SIZE] = {0};
    OMMesh3Header decoded;
    uint8_t phy_channel;

    if (om_mesh_init(&storage_a, &config_a, &mesh_a) != OM_OK
        || om_mesh_init(&storage_b, &config_b, &mesh_b) != OM_OK
        || om_mesh_init(&storage_c, &config_c, &mesh_c) != OM_OK
        || om_mesh_init(&storage_d, &config_d, &mesh_d) != OM_OK
        || om_mesh_init(&storage_e, &config_e, &mesh_e) != OM_OK
        || om_mesh_init(&storage_f, &config_f, &mesh_f) != OM_OK
        || om_mesh3_scan_init(&scan_storage, &scan) != OM_MESH3_OK
        || !mesh_a || !mesh_b || !mesh_c || !mesh_d || !mesh_e || !mesh_f
        || !scan || mesh_a == mesh_b)
        return 1;
    if (om_mesh3_key_init(&offline_key_storage, key_a, &offline_key) != OM_MESH3_OK
        || !offline_key)
        return 1;
    if (om_mesh3_selector_to_phy_channel(1, &phy_channel) != OM_MESH3_OK
        || phy_channel != 16
        || om_mesh_submit_control(mesh_a, &control) != OM_OK
        || !om_mesh_take_tx(mesh_a, &tx)
        || tx.kind != control.type)
        return 1;
    om_mesh3_key_encrypt_block(offline_key, encrypted_block, encrypted_block);
    if (om_mesh_set_airtime_us_per_byte(mesh_a, 8) != OM_OK)
        return 1;
    om_mesh_get_stats(mesh_a, &stats);
    topology_ids[0] = 99;
    if (om_mesh_strongest_direct_node(mesh_a, &topology_ids[0])
        || topology_ids[0] != 99)
        return 1;
    if (om_mesh_copy_topology(mesh_a, nodes, OM_TOPOLOGY_MAX_NODES,
                              &stats.topology_generation) != 0)
        return 1;
    if (!build_topology_advertisement(0x00070809, advertised_neighbors,
                                      2, psdu, &psdu_length)
        || om_mesh_receive_psdu(mesh_a, psdu, psdu_length, 0, 0, &event) != OM_OK
        || event.kind != OM_RECEIVE_TOPOLOGY)
        return 1;
    if (om_mesh_copy_topology(mesh_a, nodes, OM_TOPOLOGY_MAX_NODES,
                              &stats.topology_generation) != 1
        || nodes[0].node_id != 0x00070809 || !nodes[0].topology_valid
        || nodes[0].neighbor_count != 2
        || nodes[0].neighbors[0] != advertised_neighbors[0]
        || nodes[0].neighbors[1] != advertised_neighbors[1])
        return 1;
    om_mesh_get_stats(mesh_a, &stats);
    if (stats.topology_node_count != 1
        || stats.topology_advertisement_count != 1
        || stats.topology_generation == 0)
        return 1;
    if (om_mesh_copy_topology_ids(mesh_a, topology_ids, OM_TOPOLOGY_MAX_NODES) != 1
        || topology_ids[0] != 0x00070809)
        return 1;
    om_mesh_reset(mesh_a);
    om_mesh_get_stats(mesh_a, &stats);
    if (stats.topology_node_count != 0)
        return 1;
    if (OM_TOPOLOGY_MAX_NODES != OM_EXPECTED_LOCAL_OBSERVATION_NODES)
        return 1;
    for (i = 0; i < OM_EXPECTED_LOCAL_OBSERVATION_NODES; ++i) {
        if (!build_topology_advertisement(0x00070000 + i, NULL, 0,
                                          psdu, &psdu_length)
            || om_mesh_receive_psdu(mesh_a, psdu, psdu_length, 0, 0, &event) != OM_OK)
            return 1;
    }
    if (om_mesh_copy_topology(mesh_a, nodes, OM_TOPOLOGY_MAX_NODES,
                              &stats.topology_generation)
            != OM_EXPECTED_LOCAL_OBSERVATION_NODES
        || nodes[OM_EXPECTED_LOCAL_OBSERVATION_NODES - 1].node_id != 0x0007003f)
        return 1;
    if (om_mesh_copy_topology_ids(mesh_a, topology_ids, OM_TOPOLOGY_MAX_NODES) != 64
        || topology_ids[0] != 0x00070000 || topology_ids[63] != 0x0007003f)
        return 1;
    if (!build_topology_advertisement(0x00070040, NULL, 0, psdu, &psdu_length)
        || om_mesh_receive_psdu(mesh_a, psdu, psdu_length, 0, 0, &event) != OM_OK
        || om_mesh_copy_topology_ids(mesh_a, topology_ids, OM_TOPOLOGY_MAX_NODES) != 64
        || topology_ids[63] != 0x0007003f)
        return 1;
    om_mesh_receive_tick(mesh_a);
    if (om_mesh_submit_audio(mesh_a, audio, 0) != OM_ERR_DISABLED)
        return 1;
    if (om_mesh_submit_audio(mesh_b, audio, 0) != OM_OK)
        return 1;
    om_mesh_discard_local_audio(mesh_b);
    if (om_mesh_take_tx(mesh_b, &tx))
        return 1;
    for (i = 0; i < 10; ++i) {
        audio[0] = (uint8_t)i;
        if (om_mesh_submit_audio(mesh_b, audio, 0) != OM_OK
            || !om_mesh_take_tx(mesh_b, &tx)
            || tx.kind != MESH_PACKET_AUDIO_ORIGIN
            || om_mesh_encode_tx(mesh_b, &tx, psdu, sizeof psdu, &psdu_length) != OM_OK
            || om_mesh_receive_psdu(mesh_f, psdu, psdu_length, 0, 0, &event) != OM_OK
            || om_mesh_take_tx(mesh_f, &tx)
            || om_mesh_receive_psdu(mesh_e, psdu, psdu_length, 0, 0, &event) != OM_OK
            || event.kind != OM_RECEIVE_AUDIO)
            return 1;
    }
    clock_now = 10000;
    if (!om_mesh_take_tx(mesh_e, &tx)
        || tx.kind != MESH_PACKET_AUDIO_RELAY)
        return 1;
    om_mesh_advert_start(mesh_a, 0);
    om_mesh_advert_start(mesh_c, 0);
    if (om_mesh_next_deadline(mesh_a) != 0
        || om_mesh_next_deadline(mesh_c) == 0)
        return 1;
    om_mesh_advance(mesh_c, om_mesh_next_deadline(mesh_c));
    om_mesh_advance(mesh_c, om_mesh_next_deadline(mesh_c));
    clock_now = 1200000;
    if (!om_mesh_take_tx(mesh_c, &tx)
        || tx.kind != MESH_PACKET_TOPOLOGY_ADVERTISEMENT)
        return 1;
    om_mesh_report_tx(mesh_c, &tx, OM_TX_ACCEPTED);
    om_mesh_get_stats(mesh_c, &stats);
    if (stats.topology_adverts_tx_ok != 1
        || stats.last_topology_advertisement_count != tx.id_count)
        return 1;
    om_mesh_clear_tx(mesh_c);
    header.flags = MESH3_FORMAT_FAMILY_ENCODED;
    header.origin25 = 17;
    header.previous_hop25 = 17;
    header.target25 = config_a.local_node;
    header.body_length = 0;
    header.hop = 0;
    header.type = MESH_PACKET_LINK_ED_REQUEST;
    header.sequence = 2;
    if (!build_link_ed_request(&header, psdu, &psdu_length)
        || om_mesh_receive_psdu(mesh_a, psdu, psdu_length, 0, &ed_metadata, &event) != OM_OK
        || om_mesh_take_tx(mesh_a, &tx)) {
        return 1;
    }
    header.target25 = config_d.local_node;
    if (!build_link_ed_request(&header, psdu, &psdu_length)
        || om_mesh_receive_psdu(mesh_d, psdu, psdu_length, 0, &ed_metadata, &event) != OM_OK
        || !om_mesh_take_tx(mesh_d, &tx)
        || tx.kind != MESH_PACKET_LINK_ED_RESPONSE
        || tx.ed != ed_metadata.ed) {
        return 1;
    }
    if (om_version()[0] != '1'
        || OM_PROTOCOL_MESH3 != 3
        || OM_MESH3_MAX_PSDU_BYTES != 127
        || om_crc16_xmodem(message, 9) != UINT16_C(0x31c3))
        return 1;
    if (om_header_encode(&header, raw) != OM_MESH3_OK)
        return 1;
    if (om_header_decode(raw, &decoded) != OM_MESH3_OK)
        return 1;
    return decoded.origin25 == header.origin25
        && decoded.target25 == header.target25
        && decoded.type == header.type
        ? 0 : 1;
}
