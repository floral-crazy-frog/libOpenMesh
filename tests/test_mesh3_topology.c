/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void test_public_strongest_direct_node(void)
{
    OMMesh mesh = {0};
    uint32_t selected = 99;

    CHECK(!om_mesh_strongest_direct_node(&mesh, &selected) && selected == 99);
    mesh.session.topo[0] = (OMMesh3Topo){.used=1, .origin25=1,
        .last_direct_us=1, .last_rssi_dbm=-72, .rssi_valid=1};
    mesh.session.topo[1] = (OMMesh3Topo){.used=1, .origin25=3,
        .last_direct_us=2, .last_rssi_dbm=-45, .rssi_valid=1};
    mesh.session.topo[2] = (OMMesh3Topo){.used=1, .origin25=2,
        .last_direct_us=3, .last_rssi_dbm=-45, .rssi_valid=1};
    mesh.session.topo[3] = (OMMesh3Topo){.used=1, .origin25=4,
        .last_indirect_us=4, .last_rssi_dbm=-20, .rssi_valid=1};
    mesh.session.topo[4] = (OMMesh3Topo){.origin25=5,
        .last_direct_us=5, .last_rssi_dbm=0, .rssi_valid=1};
    CHECK(om_mesh_strongest_direct_node(&mesh, &selected) && selected == 2);
    mesh.session.topo[2].rssi_valid = 0;
    CHECK(om_mesh_strongest_direct_node(&mesh, &selected) && selected == 3);
    mesh.session.topo[1].last_direct_us = 0;
    mesh.session.topo[0].last_rssi_dbm = -128;
    CHECK(om_mesh_strongest_direct_node(&mesh, &selected) && selected == 1);
    mesh.session.topo[0].origin25 = 0;
    CHECK(om_mesh_strongest_direct_node(&mesh, &selected) && selected == 0);
    mesh.session.topo[0].rssi_valid = 0;
    selected = 99;
    CHECK(!om_mesh_strongest_direct_node(&mesh, &selected) && selected == 99);
}

static void test_public_topology_ids_filter_sort_and_bound_output(void)
{
    OMMesh mesh = {0};
    uint32_t ids[4] = {99, 99, 99, 99};

    CHECK(om_mesh_copy_topology_ids(NULL, ids, 4) == 0 && ids[0] == 99);
    CHECK(om_mesh_copy_topology_ids(&mesh, ids, 4) == 0 && ids[0] == 99);
    mesh.session.topo[1] = (OMMesh3Topo){.used=1, .topology_valid=1, .origin25=9};
    mesh.session.topo[3] = (OMMesh3Topo){.used=1, .topology_valid=1, .origin25=2};
    mesh.session.topo[6] = (OMMesh3Topo){.used=1, .topology_valid=1, .origin25=7};
    mesh.session.topo[8] = (OMMesh3Topo){.used=1, .origin25=1};
    mesh.session.topo[9] = (OMMesh3Topo){.topology_valid=1, .origin25=3};
    CHECK(om_mesh_copy_topology_ids(&mesh, NULL, 0) == 3);
    CHECK(om_mesh_copy_topology_ids(&mesh, ids, 0) == 3 && ids[0] == 99);
    CHECK(om_mesh_copy_topology_ids(&mesh, ids, 2) == 3);
    CHECK(ids[0] == 2 && ids[1] == 7 && ids[2] == 99 && ids[3] == 99);
    CHECK(om_mesh_copy_topology_ids(&mesh, ids, 1) == 3 && ids[0] == 2);
    CHECK(om_mesh_copy_topology_ids(&mesh, ids, 4) == 3);
    CHECK(ids[0] == 2 && ids[1] == 7 && ids[2] == 9 && ids[3] == 99);
}

static void test_public_topology_snapshot_keeps_all_fields(void)
{
    OMMesh mesh = {0};
    OMTopologyNode node;
    uint32_t generation = 0;
    OMMesh3Topo *source = &mesh.session.topo[7];

    *source = (OMMesh3Topo){
        .used = 1, .topology_valid = 1, .origin25 = 0x123456,
        .last_direct_us = 101, .last_indirect_us = 202,
        .last_topology_us = 303, .last_rssi_dbm = -128, .rssi_valid = 1,
        .id_count = 19, .history = 0xa5b6c7d8, .lifetime = 1234,
        .origin_us = 404, .direct_origin_us = 505, .phase_valid = 1,
    };
    for (unsigned i = 0; i < 19; ++i)
        source->ids[i] = 0x100 + i;
    mesh.session.topology_generation = 77;
    CHECK(om_mesh_copy_topology(&mesh, &node, 1, &generation) == 1);
    CHECK(generation == 77 && node.node_id == 0x123456);
    CHECK(node.topology_valid && node.direct_seen_us == 101);
    CHECK(node.indirect_seen_us == 202 && node.topology_seen_us == 303);
    CHECK(node.rssi_valid && node.rssi_dbm == -128);
    CHECK(node.neighbor_count == 19 && node.reception_history == 0xa5b6c7d8);
    CHECK(node.lifetime_ticks == 1234 && node.origin_us == 404);
    CHECK(node.direct_origin_us == 505 && node.phase_valid);
    for (unsigned i = 0; i < 19; ++i)
        CHECK(node.neighbors[i] == 0x100 + i);
}

static void test_topology(void)
{
    uint8_t body[MESH3_TOPOLOGY_BODY_MAX_SIZE];
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS];
    uint8_t n = 0xff;
    OMMesh3Header h;
    uint8_t frame[MESH3_OUTER_HEADER_SIZE + 6];
    OMMesh3Admit cfg = { .local25 = OM_MESH3_NO_LOCAL_ID };

    CHECK(om_topology_parse(NULL, 0, ids, &n) == OM_MESH3_OK);
    CHECK(n == 0);

    memset(body, 0, sizeof body);
    body[0] = 0x02;
    body[3] = 0x01;
    body[4] = 0x02;
    body[5] = 0x03;
    body[6] = 0x04;
    body[7] = 0x05;
    body[8] = 0x06;
    CHECK(om_topology_parse(body, 9, ids, &n) == OM_MESH3_OK);
    CHECK(n == 2);
    CHECK(ids[0] == 0x00030201);
    CHECK(ids[1] == 0x01060504);
    CHECK(om_topology_parse(body, 4, ids, &n) == OM_MESH3_ERR_LENGTH);
    CHECK(om_topology_parse(body, 7, ids, &n) == OM_MESH3_ERR_LENGTH);
    CHECK(om_topology_parse(body, 63, ids, &n) == OM_MESH3_ERR_LENGTH);

    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x11;
    h.previous_hop25 = 0x11;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.body_length = 6;
    memset(frame, 0, sizeof frame);
    om_header_encode(&h, frame);
    memcpy(frame + 17, body, 6);
    CHECK(om_rx_admit(frame, sizeof frame, &cfg, &h) == OM_MESH3_OK);

    h.body_length = 4;
    om_header_encode(&h, frame);
    CHECK(om_rx_admit(frame, MESH3_OUTER_HEADER_SIZE + 4, &cfg, &h) == OM_MESH3_ERR_LENGTH);

    {
        uint32_t ids[2] = { 0x00030201, 0x01060504 };
        uint8_t built[9], n = 0xff;
        uint32_t back[MESH3_TOPOLOGY_MAX_IDS];
        uint8_t bn = 0;
        CHECK(om_topology_build(ids, 2, built, &n) == OM_MESH3_OK);
        CHECK(n == 9);
        CHECK(om_topology_parse(built, n, back, &bn) == OM_MESH3_OK);
        CHECK(bn == 2);
        CHECK(back[0] == ids[0]);
        CHECK(back[1] == ids[1]);
        CHECK(om_topology_build(ids, 0, built, &n) == OM_MESH3_OK);
        CHECK(n == 0);
    }
}

static void test_session_topology_table(void)
{
    OMMesh3 m;
    OMMesh3In in;
    uint8_t body[9];
    uint8_t n = 9;
    uint32_t ids[2] = { 0x10, 0x20 };
    OMMesh3Header h;

    om_test_session_reset(&m, 0xabc);
    CHECK(om_topology_build(ids, 2, body, &n) == OM_MESH3_OK);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x11;
    h.previous_hop25 = 0x11;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.body_length = n;
    h.sequence = 3;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.body = body;
    in.body_len = n;
    in.rx_time_us = 123456;
    in.metadata.ed = 51;
    in.metadata.ed_valid = 1;
    CHECK(m.topology_generation == 0);
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topology_generation != 0);
    uint32_t first_generation = m.topology_generation;
    CHECK(m.topo_count == 1);
    CHECK(m.topo[0].origin25 == 0x11);
    CHECK(m.topo[0].topology_valid == 1);
    CHECK(m.topo[0].lifetime == MESH3_TOPOLOGY_LIFETIME_TICKS);
    CHECK(m.topo[0].id_count == 2);
    CHECK(m.topo[0].ids[1] == 0x20);
    CHECK(m.topo[0].history == 1);
    CHECK(m.topo[0].last_direct_us == 123456);
    CHECK(m.topo[0].last_indirect_us == 0);
    CHECK(m.topo[0].last_topology_us == 123456);
    CHECK(m.topo[0].rssi_valid == 1);
    CHECK(m.topo[0].last_rssi_dbm == -43);
    CHECK(!m.topo[1].used);
    CHECK(!m.topo[2].used);

    h.sequence = 4;
    in.rx_time_us = 234567;
    in.metadata.ed_valid = 0;
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    /* A periodic refresh only changes observation metadata, not membership. */
    CHECK(m.topology_generation == first_generation);
    CHECK(m.topo_count == 1);
    CHECK(m.topo[0].history == 3);
    CHECK(m.topo[0].last_seq == 4);
    CHECK(m.topo[0].last_direct_us == 234567);
    CHECK(m.topo[0].last_topology_us == 234567);
    CHECK(m.topo[0].rssi_valid == 0);

    ids[1] = 0x30;
    CHECK(om_topology_build(ids, 2, body, &n) == OM_MESH3_OK);
    h.sequence = 5;
    in.hdr = h;
    in.rx_time_us = 345678;
    in.body_len = n;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topology_generation != first_generation);

    h.sequence = 5;
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topo[0].history == 1);
}

static void test_session_forwarded_topology_observation(void)
{
    OMMesh3 m;
    OMMesh3In in;
    OMMesh3Header h;
    uint8_t body[6], body_len;
    uint32_t id = 0x030003;

    om_test_session_reset(&m, 0xabc);
    CHECK(om_topology_build(&id, 1, body, &body_len) == OM_MESH3_OK);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x010001;
    h.previous_hop25 = 0x020002;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.body_length = body_len;
    h.sequence = 7;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.rx_time_us = 10000;
    in.body = body;
    in.body_len = body_len;
    in.metadata.ed = 51;
    in.metadata.ed_valid = 1;

    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topo_count == 1);
    CHECK(m.topo[0].used && m.topo[0].origin25 == 0x010001);
    CHECK(m.topo[0].topology_valid && m.topo[0].last_indirect_us == 10000);
    CHECK(m.topo[0].last_direct_us == 0 && !m.topo[0].rssi_valid);
    CHECK(!m.topo[1].used);
    CHECK(!m.topo[2].used);
}

static void test_session_topology_rows_expire(void)
{
    OMMesh3 m;
    OMMesh3In in;
    OMMesh3Header h;
    uint32_t ids[2] = {0x21, 0x22};
    uint8_t body[9], body_len;

    om_test_session_reset(&m, 0xabc);
    CHECK(om_topology_build(ids, 2, body, &body_len) == OM_MESH3_OK);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x11;
    h.previous_hop25 = 0x11;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.body_length = body_len;
    h.sequence = 1;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.rx_time_us = 10000;
    in.body = body;
    in.body_len = body_len;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    ids[0] = 0x23;
    CHECK(om_topology_build(ids, 1, body, &body_len) == OM_MESH3_OK);
    h.sequence = 2;
    h.body_length = body_len;
    in.hdr = h;
    in.rx_time_us = 20000;
    in.body_len = body_len;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topo[0].id_count == 1 && m.topo[0].ids[0] == 0x23);
    CHECK(m.topo[0].last_topology_us == 20000);
    CHECK(om_topology_expire(&m, 60020000) == 0);
    CHECK(om_topology_expire(&m, 60020001) == 1);
    CHECK(m.topo_count == 0 && !m.topo[0].used);
}

static void test_session_topology_capacity_ignores_unknown_origin(void)
{
    OMMesh3 m;
    OMMesh3In in;
    OMMesh3Header h;
    uint8_t i;

    om_test_session_reset(&m, 0xabc);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.sequence = 1;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.rx_time_us = 100;
    for (i = 0; i < OM_MESH3_TOPOLOGY_CAPACITY; ++i) {
        h.origin25 = 0x100 + i;
        h.previous_hop25 = h.origin25;
        in.hdr = h;
        CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    }
    CHECK(m.topo_count == OM_MESH3_TOPOLOGY_CAPACITY);

    h.origin25 = 0x100;
    h.previous_hop25 = h.origin25;
    in.rx_time_us = 200;
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);

    h.origin25 = 0x200;
    h.previous_hop25 = h.origin25;
    in.rx_time_us = 300;
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.topo_count == OM_MESH3_TOPOLOGY_CAPACITY);
    {
        uint8_t has_100 = 0;
        uint8_t has_200 = 0;
        uint8_t j;
        for (j = 0; j < OM_MESH3_TOPOLOGY_CAPACITY; ++j) {
            if (m.topo[j].used && m.topo[j].origin25 == 0x100)
                has_100 = 1;
            if (m.topo[j].used && m.topo[j].origin25 == 0x200)
                has_200 = 1;
        }
        CHECK(has_100);
        CHECK(!has_200);
    }
}

static void test_session_topology_advert_selects_best_19(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    uint8_t i;

    om_test_session_reset(&m, 0xabc);
    for (i = 0; i < MESH3_TOPOLOGY_MAX_RECORDS; ++i) {
        m.topo[i].used = 1;
        m.topo[i].topology_valid = 1;
        m.topo[i].origin25 = i ? 0x100 + i - 1 : 0x200;
        m.topo[i].history = (UINT32_C(1) << MESH3_TOPOLOGY_EMIT_MIN_RECEIVE_BITS) - 1;
        m.topo[i].lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    }
    m.topo[0].history = UINT32_MAX;
    m.topo_count = MESH3_TOPOLOGY_MAX_RECORDS;
    m.advert_count = 1;
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(tx.id_count == MESH3_TOPOLOGY_MAX_IDS);
    CHECK(tx.hdr.body_length == MESH3_TOPOLOGY_BODY_MAX_SIZE);
    CHECK(tx.ids[0] == 0x200);
    for (i = 1; i < MESH3_TOPOLOGY_MAX_IDS; ++i)
        CHECK(tx.ids[i] == 0x100 + i - 1);
}

/* A peer at candidate slot -3 contributes directional side A; slot -3 wins. */
static void test_session_advert_uses_directional_phase_slot(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;

    om_test_session_reset(&m, 0xabc);
    m.advert_count = 4;
    m.topo[0].used = 1;
    m.topo[0].topology_valid = 1;
    m.topo[0].origin25 = 0x123;
    m.topo[0].lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    m.topo[0].last_direct_us = om_test_now_us;
    m.topo[0].origin_us = om_test_now_us;
    m.topo[0].direct_origin_us = om_test_now_us;
    m.topo[0].phase_valid = 1;

    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(tx.origin_us == 1000);
    CHECK(m.topology_adverts_queued == 1);
    CHECK(m.topology_adverts_polled == 1);
}

/* A same-phase direct peer within the cluster guard leaves the lower
 * local ordering key on the nominal Type-2 slot. */
static void test_session_advert_cluster_keeps_preceding_local_on_nominal_slot(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    uint8_t i;

    om_test_session_reset(&m, 0x00000100);
    m.advert_count = 4;
    m.topo[0].used = 1;
    m.topo[0].topology_valid = 1;
    m.topo[0].origin25 = 0x00000123;
    m.topo[0].lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    m.topo[0].last_direct_us = om_test_now_us;
    m.topo[0].origin_us = om_test_now_us;
    m.topo[0].direct_origin_us = om_test_now_us + MESH3_ADVERT_NOMINAL_LEAD_US;
    m.topo[0].phase_valid = 1;

    for (i = 0; i < 3; ++i) {
        om_pcm_tick(&m);
        CHECK(om_poll_tx(&m, &tx) == 0);
        om_test_now_us += MESH3_MAINTENANCE_TICK_US;
    }
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(tx.origin_us == 61000);
}

/* A 100-us cluster keeps only the ID-selected directed boundary. */
static void test_session_advert_cluster_selects_directed_side_slot(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    uint8_t i;

    /* n=0, p=100: local key follows, so side B remains and slot +3 wins. */
    om_test_session_reset(&m, 0x00000043);
    om_test_now_us = 1140000;
    m.advert_count = 4;
    m.topo[0].used = 1;
    m.topo[0].topology_valid = 1;
    m.topo[0].origin25 = 0x00000042;
    m.topo[0].lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    m.topo[0].direct_origin_us = 100;
    m.topo[0].phase_valid = 1;
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 0);
    for (i = 1; i < 6; ++i) {
        om_test_now_us += MESH3_MAINTENANCE_TICK_US;
        om_pcm_tick(&m);
        CHECK(om_poll_tx(&m, &tx) == 0);
    }
    om_test_now_us += MESH3_MAINTENANCE_TICK_US;
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.origin_us == 1260000);

    /* n=0, p=phase-100: local key precedes, so side A remains and -3 wins. */
    om_test_session_reset(&m, 0x00000042);
    om_test_now_us = 1140000;
    m.advert_count = 4;
    m.topo[0].used = 1;
    m.topo[0].topology_valid = 1;
    m.topo[0].origin25 = 0x00000043;
    m.topo[0].lifetime = MESH3_TOPOLOGY_LIFETIME_TICKS;
    m.topo[0].direct_origin_us = MESH3_ADVERT_PHASE_US - 100;
    m.topo[0].phase_valid = 1;
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.origin_us == 1140000);
}

/* A reversed ID comparison, failing to clear the opposite side, or treating
 * the family bit as a non-ordering field must fail this contract. */
static void test_topology_cluster_fold_uses_local_id_order(void)
{
    OMTopologyClusterSides sides;

    sides = om_topology_cluster_fold(0x00000042, 0x00000043, 17, 29);
    CHECK(sides.a_us == 17);
    CHECK(sides.b_us == 0);

    sides = om_topology_cluster_fold(0x00000043, 0x00000042, 17, 29);
    CHECK(sides.a_us == 0);
    CHECK(sides.b_us == 29);

    sides = om_topology_cluster_fold(0x00000042, 0x01000042, 17, 29);
    CHECK(sides.a_us == 17);
    CHECK(sides.b_us == 0);

    /* Firmware order is low 24 bits first, family bit only on equality. */
    sides = om_topology_cluster_fold(0x01000000, 0x00ffffff, 17, 29);
    CHECK(sides.a_us == 17);
    CHECK(sides.b_us == 0);

    sides = om_topology_cluster_fold(0x00000042, 0x00000042, 17, 29);
    CHECK(sides.a_us == 0);
    CHECK(sides.b_us == 29);
}

void om_test_mesh3_topology(void)
{

    RUN_TEST(test_public_strongest_direct_node);

    RUN_TEST(test_public_topology_ids_filter_sort_and_bound_output);

    RUN_TEST(test_public_topology_snapshot_keeps_all_fields);

    RUN_TEST(test_topology);

    RUN_TEST(test_session_topology_table);

    RUN_TEST(test_session_forwarded_topology_observation);

    RUN_TEST(test_session_topology_rows_expire);

    RUN_TEST(test_session_topology_capacity_ignores_unknown_origin);

    RUN_TEST(test_session_topology_advert_selects_best_19);

    RUN_TEST(test_session_advert_uses_directional_phase_slot);

    RUN_TEST(test_session_advert_cluster_keeps_preceding_local_on_nominal_slot);

    RUN_TEST(test_session_advert_cluster_selects_directed_side_slot);

    RUN_TEST(test_topology_cluster_fold_uses_local_id_order);

}
