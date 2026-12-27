/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void test_session_pcm_and_advert(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    OMMesh3In in;
    OMMesh3Header h;
    uint16_t i;

    om_test_session_reset(&m, 0xabc);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x11;
    h.previous_hop25 = 0x11;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.sequence = 1;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    for (i = 0; i < MESH3_TOPOLOGY_LIFETIME_TICKS; i++)
        om_pcm_tick(&m);
    CHECK(m.topo_count == 0);

    om_test_session_reset(&m, 0xabc);
    CHECK(om_poll_tx(&m, &tx) == 0);
    for (i = 0; i < MESH3_ADVERT_PERIOD_TICKS; i++)
        om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(tx.hdr.origin25 == 0xabc);
    CHECK(tx.hdr.previous_hop25 == 0xabc);
    CHECK(tx.hdr.target25 == MESH3_BROADCAST_COMPRESSED_NODE_ID);
    CHECK(tx.hdr.type == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(om_poll_tx(&m, &tx) == 0);
}

static void test_session_rx_tick_is_maintenance_only(void)
{
    OMMesh3 m;
    OMMesh3In in;
    OMMesh3Header h;
    uint16_t i;

    om_test_session_reset(&m, 0xabc);
    h = om_test_audio_header(0x11, 0x11, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_OK);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x22;
    h.previous_hop25 = 0x22;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(m.advert_count == MESH3_ADVERT_PERIOD_TICKS);

    for (i = 0; i < MESH3_PEER_IDLE_TICKS; i++)
        om_rx_tick(&m);
    CHECK(m.peers[0].used == 0);
    CHECK(m.topo_count == 1);
    CHECK(m.advert_count == MESH3_ADVERT_PERIOD_TICKS);
    for (i = 0; i < MESH3_TOPOLOGY_LIFETIME_TICKS; i++)
        om_rx_tick(&m);
    CHECK(m.topo_count == 0);
    CHECK(om_poll_tx(&m, &(OMMesh3Tx){0}) == 0);
}

static void test_session_link_ed(void)
{
    OMMesh3 m;
    OMMesh3In in;
    OMMesh3Tx tx;
    OMMesh3Header h;

    om_test_session_reset(&m, 0xabc);
    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED;
    h.origin25 = 0x11;
    h.previous_hop25 = 0x11;
    h.target25 = 0xabc;
    h.type = MESH_PACKET_LINK_ED_REQUEST;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.metadata.ed_valid = 1;
    in.metadata.ed = 37;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_LINK_ED_RESPONSE);
    CHECK(tx.control_body[0] == 37);
    CHECK(tx.hdr.type == MESH_PACKET_LINK_ED_RESPONSE);
    CHECK(tx.hdr.target25 == 0x11);
    CHECK(tx.hdr.origin25 == 0xabc);
    CHECK(tx.hdr.body_length == MESH_LINK_ED_BODY_SIZE);

    h.target25 = 0x99;
    in.hdr = h;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    CHECK(om_poll_tx(&m, &tx) == 0);
}

static void test_session_peer_evict(void)
{
    OMMesh3 m;
    OMMesh3Header h;
    uint8_t i;
    uint16_t t;
    uint8_t used;

    om_test_session_reset(&m, 0xabc);
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++) {
        h = om_test_audio_header(0x21 + i, 0x21 + i, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
        CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_OK);
    }
    h = om_test_audio_header(0x30, 0x30, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_ERR_FULL);
    for (t = 0; t < MESH3_PEER_IDLE_TICKS - 1; t++)
        om_pcm_tick(&m);
    CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_ERR_FULL);
    om_pcm_tick(&m);
    used = 0;
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++)
        used += m.peers[i].used;
    CHECK(used == 0);
    CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_OK);

    om_test_session_reset(&m, 0xabc);
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++) {
        h = om_test_audio_header(0x21 + i, 0x21 + i, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
        CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_OK);
    }
    for (t = 2; t <= MESH3_PEER_IDLE_TICKS + 1; t++) {
        h = om_test_audio_header(0x21, 0x21, 0, MESH_PACKET_AUDIO_ORIGIN, (uint8_t)t);
        CHECK(om_test_feed_audio(&m, &h, t, 0) == OM_MESH3_OK);
        om_pcm_tick(&m);
    }
    CHECK(m.peers[0].used);
    CHECK(m.peers[0].origin25 == 0x21);
    used = 0;
    for (i = 0; i < MESH_AUDIO_PEER_RECORDS; i++)
        used += m.peers[i].used;
    CHECK(used == 1);
    h = om_test_audio_header(0x30, 0x30, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    CHECK(om_test_feed_audio(&m, &h, 1, 0) == OM_MESH3_OK);
}

static void test_session_rx_age(void)
{
    OMMesh3 m;
    OMMesh3AudioOut heard;
    OMMesh3In in;
    OMMesh3Header h;
    uint32_t air;

    om_test_session_reset(&m, 0xabc);
    m.us_per_byte = OM_PHY_AIRTIME_US_PER_BYTE_2MBIT;
    om_test_now_us = 10000;
    h = om_test_audio_header(0x11, 0x11, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    h.transmit_age_10us = 100;
    CHECK(om_test_feed_audio(&m, &h, 1, &heard) == OM_MESH3_OK);
    air = om_airtime_us(m.us_per_byte, MESH3_PROTECTED_BODY_SIZE);
    CHECK(heard.origin_us == om_backproject_us(10000, 100, air));
    CHECK(m.peers[0].origin_us == heard.origin_us);

    memset(&h, 0, sizeof h);
    h.flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG;
    h.origin25 = 0x22;
    h.previous_hop25 = 0x22;
    h.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    h.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    h.transmit_age_10us = 50;
    memset(&in, 0, sizeof in);
    in.hdr = h;
    in.rx_time_us = 20000;
    CHECK(om_rx(&m, &in, 0) == OM_MESH3_OK);
    air = om_airtime_us(m.us_per_byte, 0);
    CHECK(m.topo[0].origin_us == om_backproject_us(20000, 50, air));
}

void om_test_mesh3_session(void)
{

    RUN_TEST(test_session_pcm_and_advert);

    RUN_TEST(test_session_rx_tick_is_maintenance_only);

    RUN_TEST(test_session_link_ed);

    RUN_TEST(test_session_peer_evict);

    RUN_TEST(test_session_rx_age);

}
