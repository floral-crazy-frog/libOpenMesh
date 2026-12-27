/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void test_session_audio_and_origin_tx(void)
{
    OMMesh3 m;
    OMMesh3AudioOut heard;
    OMMesh3Tx tx;
    OMMesh3Header h;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    uint32_t local = 0xabc;

    om_test_session_reset(&m, local);
    h = om_test_audio_header(0x11, 0x11, 0, MESH_PACKET_AUDIO_ORIGIN, 1);
    CHECK(om_test_feed_audio(&m, &h, 1, &heard) == OM_MESH3_OK);
    CHECK(heard.origin25 == 0x11);
    CHECK(heard.position == mesh3_audio_position(1, 3));
    CHECK(heard.payload[0] == 1);
    CHECK(m.peers[0].used);
    CHECK(om_test_feed_audio(&m, &h, 1, &heard) == OM_MESH3_ERR_POSITION);

    h.sequence = 2;
    CHECK(om_test_feed_audio(&m, &h, 2, &heard) == OM_MESH3_OK);

    memset(payload, 0x5a, sizeof payload);
    CHECK(om_tx_audio(&m, payload) == OM_MESH3_OK);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_AUDIO_ORIGIN);
    CHECK(tx.hdr.origin25 == local);
    CHECK(tx.hdr.previous_hop25 == local);
    CHECK(tx.hdr.hop == 0);
    CHECK(tx.hdr.type == MESH_PACKET_AUDIO_ORIGIN);
    CHECK(tx.hdr.sequence == 1);
    CHECK(tx.counter23 == 1);
    CHECK(tx.payload[0] == 0x5a);
    CHECK(tx.hdr.transmit_age_10us == om_transmit_age(0));
}

static void test_session_audio_queue_full_preserves_next_counter(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    uint8_t i;

    om_test_session_reset(&m, 0xabc);
    memset(payload, 0x5a, sizeof payload);
    m.tx_counter23 = 0x123u;
    m.tx_seq = 0x7eu;
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; ++i)
        m.q[i].used = 1;

    CHECK(om_tx_audio_at(&m, payload, 1000) == OM_MESH3_ERR_FULL);
    CHECK(m.tx_counter23 == 0x123u);
    CHECK(m.tx_seq == 0x7eu);

    memset(m.q, 0, sizeof m.q);
    CHECK(om_tx_audio_at(&m, payload, 1000) == OM_MESH3_OK);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.counter23 == 0x124u);
    CHECK(tx.hdr.sequence == 0x7fu);
}

static void test_session_topology_queue_full_preserves_sequence(void)
{
    OMMesh3 m;
    OMMesh3Tx tx;
    uint8_t i;

    om_test_session_reset(&m, 0xabc);
    m.tx_seq = 0x7eu;
    m.advert_pending = 1;
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; ++i)
        m.q[i].used = 1;

    om_pcm_tick(&m);
    CHECK(m.tx_seq == 0x7eu);
    CHECK(m.advert_pending);

    memset(m.q, 0, sizeof m.q);
    om_pcm_tick(&m);
    CHECK(om_poll_tx(&m, &tx) == 1);
    CHECK(tx.kind == MESH_PACKET_TOPOLOGY_ADVERTISEMENT);
    CHECK(tx.hdr.sequence == 0x7fu);
}

void om_test_mesh3_tx(void)
{

    RUN_TEST(test_session_audio_and_origin_tx);

    RUN_TEST(test_session_audio_queue_full_preserves_next_counter);

    RUN_TEST(test_session_topology_queue_full_preserves_sequence);

}
