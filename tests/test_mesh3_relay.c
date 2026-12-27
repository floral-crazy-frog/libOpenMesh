/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void test_session_relay(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    OMMesh3Header h;
    uint32_t c;
    uint32_t local = 0xabc;

    om_test_session_reset(&m, local);
    h = om_test_audio_header(0x11, 0x11, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    for (c = 1; c <= 9; c++) {
        h.sequence = (uint8_t)c;
        CHECK(om_test_feed_audio(&m, &h, c, 0) == OM_MESH3_OK);
        CHECK(om_poll_tx(&m, &tx) == 0);
    }
    h.sequence = 10;
    CHECK(om_test_feed_audio(&m, &h, 10, 0) == OM_MESH3_OK);
    CHECK(om_poll_tx(&m, &tx) == 0);
    om_test_now_us += 3000;
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_AUDIO_RELAY);
    CHECK(tx.hdr.type == MESH_PACKET_AUDIO_RELAY);
    CHECK(tx.hdr.hop == 1);
    CHECK(tx.hdr.origin25 == 0x11);
    CHECK(tx.hdr.previous_hop25 == local);
    CHECK(tx.hdr.sequence == 10);
    CHECK(tx.counter23 == 10);

    om_test_session_reset(&m, local);
    h = om_test_audio_header(0x11, 0x11, 4, MESH_PACKET_AUDIO_RELAY, 1);
    for (c = 1; c <= 16; c++) {
        h.sequence = (uint8_t)c;
        CHECK(om_test_feed_audio(&m, &h, c, 0) == OM_MESH3_OK);
    }
    CHECK(om_poll_tx(&m, &tx) == 0);
}

static void test_topology_requires_relay_only_for_missing_direct_coverage(void)
{
    OMRelayPolicy policy = {
        .quality_window = 16,
        .fallback_budget = 50,
        .hop_limit = 4,
    };
    OMMesh3Topo nodes[OM_MESH3_TOPOLOGY_CAPACITY];
    OMMesh3Header packet;
    OMRelayInput input;

    memset(nodes, 0, sizeof nodes);
    memset(&packet, 0, sizeof packet);
    packet.origin25 = 0x11;
    packet.previous_hop25 = 0x22;
    nodes[0].used = 1;
    nodes[0].topology_valid = 1;
    nodes[0].origin25 = packet.origin25;
    memset(&input, 0, sizeof input);
    input.policy = &policy;
    input.nodes = nodes;
    input.node_capacity = OM_MESH3_TOPOLOGY_CAPACITY;
    input.topology_count = 1;
    input.packet = &packet;
    input.rx_quality_bits = 0x3ff;

    CHECK(!om_topology_requires_relay(nodes, OM_MESH3_TOPOLOGY_CAPACITY, 1,
                                      packet.origin25, packet.previous_hop25));
    CHECK(om_should_relay(&input) == OM_RELAY_NO);

    nodes[1].used = 1;
    nodes[1].topology_valid = 1;
    nodes[1].origin25 = 0x33;
    input.topology_count = 2;
    CHECK(om_topology_requires_relay(nodes, OM_MESH3_TOPOLOGY_CAPACITY, 2,
                                     packet.origin25, packet.previous_hop25));
    CHECK(om_should_relay(&input) == OM_RELAY_YES_QUALIFIED);

    nodes[1].ids[0] = packet.origin25;
    nodes[1].id_count = 1;
    CHECK(!om_topology_requires_relay(nodes, OM_MESH3_TOPOLOGY_CAPACITY, 2,
                                      packet.origin25, packet.previous_hop25));
    CHECK(om_should_relay(&input) == OM_RELAY_NO);

    input.rx_quality_bits = 0x1;
    input.fallback = 50;
    CHECK(om_should_relay(&input) == OM_RELAY_NO);

    nodes[1].ids[0] = 0x44;
    CHECK(om_should_relay(&input) == OM_RELAY_YES_FALLBACK);

    input.topology_count = 0;
    input.nodes = NULL;
    input.node_capacity = 0;
    CHECK(om_topology_requires_relay(NULL, 0, 0, packet.origin25,
                                     packet.previous_hop25));
    CHECK(om_should_relay(&input) == OM_RELAY_YES_FALLBACK);

    input.nodes = nodes;
    input.node_capacity = OM_MESH3_TOPOLOGY_CAPACITY;
    input.topology_count = 2;
    input.rx_quality_bits = 0x3ff;
    packet.hop = 4;
    CHECK(om_should_relay(&input) == OM_RELAY_NO);
    packet.hop = 3;
    CHECK(om_should_relay(&input) == OM_RELAY_YES_QUALIFIED);
    input.fallback = 0;
    input.rx_quality_bits = 0x1;
    CHECK(om_should_relay(&input) == OM_RELAY_NO);
}

void om_test_mesh3_relay(void)
{

    RUN_TEST(test_session_relay);

    RUN_TEST(test_topology_requires_relay_only_for_missing_direct_coverage);

}
