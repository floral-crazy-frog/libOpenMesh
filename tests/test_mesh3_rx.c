/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void expect_rx_frame_rejected(
    OMMesh3 *m,
    const OMMesh3Key *aes,
    uint8_t *frame,
    size_t frame_len,
    int expected
) {
    OMMesh3 before = *m;
    uint8_t wire_before[MESH3_AUDIO_PHR_LENGTH];

    CHECK(frame_len <= sizeof wire_before);
    memcpy(wire_before, frame, frame_len);
    OMMesh3RxMetadata metadata = {.ed = 37, .ed_valid = 1};
    CHECK(om_rx_frame_with_metadata(m, aes, frame, frame_len, 10000, &metadata, 0) == expected);
    CHECK(memcmp(m, &before, sizeof before) == 0);
    CHECK(memcmp(frame, wire_before, frame_len) == 0);
}

static void make_link_ed_request(uint8_t frame[MESH3_OUTER_HEADER_SIZE + MESH_PHY_FCS_SIZE], uint32_t target)
{
    OMMesh3Header hdr;

    memset(&hdr, 0, sizeof hdr);
    hdr.flags = MESH3_FORMAT_FAMILY_ENCODED;
    hdr.origin25 = 0x00000011;
    hdr.previous_hop25 = 0x00000011;
    hdr.target25 = target;
    hdr.type = MESH_PACKET_LINK_ED_REQUEST;
    memset(frame, 0, MESH3_OUTER_HEADER_SIZE + MESH_PHY_FCS_SIZE);
    CHECK(om_header_encode(&hdr, frame) == OM_MESH3_OK);
}

static size_t make_clear_control_psdu(uint8_t type, const uint8_t *body,
                                      uint8_t body_length, uint32_t target,
                                      uint8_t *psdu)
{
    OMMesh3Header header = {
        .flags = MESH3_FORMAT_FAMILY_ENCODED,
        .group_id = MESH_OPEN_MESH_SCOPE_ID,
        .origin25 = 0x00000011,
        .previous_hop25 = 0x00000011,
        .target25 = target,
        .body_length = body_length,
        .type = type,
        .sequence = 3,
    };
    size_t record_length = MESH3_OUTER_HEADER_SIZE + body_length;
    size_t psdu_length = record_length + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE;
    uint16_t crc;

    if (type == MESH_PACKET_GROUP_ID_ADVERTISEMENT
        || type == MESH_PACKET_GROUP_ID_RESPONSE)
        header.group_id = MESH3_WILDCARD_GROUP_ID;
    if (target == MESH3_BROADCAST_COMPRESSED_NODE_ID)
        header.flags |= MESH3_OUTER_BROADCAST_FLAG;
    CHECK(om_header_encode(&header, psdu) == OM_MESH3_OK);
    if (body_length)
        memcpy(psdu + MESH3_OUTER_HEADER_SIZE, body, body_length);
    crc = om_crc16_xmodem(psdu, record_length);
    psdu[record_length] = (uint8_t)crc;
    psdu[record_length + 1] = (uint8_t)(crc >> 8);
    crc = om_phy_fcs(psdu, record_length + MESH3_OUTER_CRC_SIZE);
    psdu[psdu_length - 2] = (uint8_t)crc;
    psdu[psdu_length - 1] = (uint8_t)(crc >> 8);
    return psdu_length;
}

static void test_rx_admit(void)
{
    OMMesh3Key aes;
    uint8_t frame[MESH3_AUDIO_PHR_LENGTH];
    OMMesh3Header hdr;
    OMMesh3Admit cfg = { .local25 = 0x00000abc, .known_origin = 0, .last_position = 0 };

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    memset(frame, 0, sizeof frame);
    om_test_make_plain_audio(frame, 5);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);

    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_OK);
    CHECK(hdr.type == MESH_PACKET_AUDIO_ORIGIN);
    CHECK(om_rx_admit(frame, MESH3_AUDIO_PHR_LENGTH, &cfg, &hdr) == OM_MESH3_OK);
    CHECK(om_rx_admit(frame, 17, &cfg, &hdr) == OM_MESH3_ERR_LENGTH);
    CHECK(om_rx_admit(frame, 117, &cfg, &hdr) == OM_MESH3_ERR_LENGTH);

    frame[0] &= (uint8_t)~MESH3_FORMAT_FAMILY_MASK;
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_FORMAT);
    om_test_make_plain_audio(frame, 5);
    om_protect_audio(&aes, frame);

    {
        OMMesh3Header h;
        om_header_decode(frame, &h);
        h.group_id = 1;
        om_header_encode(&h, frame);
        CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_SCOPE);
    }
    om_test_make_plain_audio(frame, 5);
    om_protect_audio(&aes, frame);
    {
        OMMesh3Header h;
        om_header_decode(frame, &h);
        h.origin25 = cfg.local25;
        om_header_encode(&h, frame);
        CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_SELF);
        h.origin25 = 0x00a1b2c3;
        h.previous_hop25 = cfg.local25;
        om_header_encode(&h, frame);
        CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_SELF);
    }
    om_test_make_plain_audio(frame, 5);
    om_protect_audio(&aes, frame);
    {
        OMMesh3Header h;
        om_header_decode(frame, &h);
        h.type = MESH_PACKET_TYPE0_HOP_ACK;
        h.body_length = 0;
        om_header_encode(&h, frame);
        CHECK(om_rx_admit(frame, MESH3_OUTER_HEADER_SIZE + 1, &cfg, &hdr) == OM_MESH3_ERR_TYPE);
    }
    om_test_make_plain_audio(frame, 5);
    om_protect_audio(&aes, frame);
    frame[19] &= (uint8_t)~0x80;
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_PROTECT);

    om_test_make_plain_audio(frame, 5);
    om_protect_audio(&aes, frame);
    {
        uint32_t incoming = mesh3_audio_position(5, MESH3_AUDIO_CODEC_FRAMES_PER_RECORD);
        cfg.known_origin = 1;
        cfg.last_position = incoming;
        CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_POSITION);
        cfg.last_position = incoming - MESH_AUDIO_CODEC_FRAME_SAMPLES;
        CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_OK);
        cfg.known_origin = 0;
    }

    om_test_make_plain_audio(frame, MESH3_RECORD_COUNTER_MASK);
    om_protect_audio(&aes, frame);
    {
        uint32_t last = mesh3_audio_position(MESH3_RECORD_COUNTER_MASK, MESH3_AUDIO_CODEC_FRAMES_PER_RECORD);
        uint8_t wrap[MESH3_PROTECTED_FRAME_SIZE];
        om_test_make_plain_audio(wrap, 0);
        om_protect_audio(&aes, wrap);
        cfg.known_origin = 1;
        cfg.last_position = last;
        CHECK(om_rx_admit(wrap, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_OK);
        cfg.known_origin = 0;
    }
}

static void test_rx_frame_audio_boundary(void)
{
    OMMesh3 m;
    OMMesh3Key aes;
    OMMesh3AudioOut heard;
    uint8_t frame[MESH3_AUDIO_PHR_LENGTH];
    uint8_t before[MESH3_AUDIO_PHR_LENGTH];

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    memset(frame, 0, sizeof frame);
    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[118] = 0xaa;
    frame[119] = 0x55;
    memcpy(before, frame, sizeof frame);

    om_test_session_reset(&m, 0x00000abc);
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE,
                            10000, &heard) == OM_MESH3_OK);
    CHECK(heard.origin25 == 0x00a1b2c3);
    CHECK(heard.position == mesh3_audio_position(7, MESH3_AUDIO_CODEC_FRAMES_PER_RECORD));
    CHECK(heard.payload[0] == 0);
    CHECK(heard.payload[95] == 95);
    CHECK(memcmp(frame, before, sizeof frame) == 0);

    om_test_session_reset(&m, 0x00000abc);
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_AUDIO_PHR_LENGTH,
                            10000, &heard) == OM_MESH3_ERR_LENGTH);
    CHECK(heard.payload[0] == 0);
    CHECK(heard.payload[95] == 95);
    CHECK(memcmp(frame, before, sizeof frame) == 0);
}

static void test_rx_frame_rejections_leave_state_unchanged(void)
{
    OMMesh3 m;
    OMMesh3Key aes;
    uint8_t frame[MESH3_AUDIO_PHR_LENGTH];
    OMMesh3Header hdr;

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    memset(frame, 0, sizeof frame);
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_OUTER_HEADER_SIZE, OM_MESH3_ERR_FORMAT);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_header_decode(frame, &hdr);
    hdr.body_length = (uint8_t)(MESH3_PROTECTED_BODY_SIZE + 1);
    om_header_encode(&hdr, frame);
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_LENGTH);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[0] &= (uint8_t)~MESH3_FORMAT_FAMILY_MASK;
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_FORMAT);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_header_decode(frame, &hdr);
    hdr.group_id = 1;
    om_header_encode(&hdr, frame);
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_SCOPE);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_header_decode(frame, &hdr);
    hdr.origin25 = 0x00000abc;
    om_header_encode(&hdr, frame);
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_SELF);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[19] &= (uint8_t)~0x80;
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_PROTECT);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[20] ^= 1;
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_CRC);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_header_decode(frame, &hdr);
    hdr.type = MESH_PACKET_TYPE0_HOP_ACK;
    om_header_encode(&hdr, frame);
    om_test_session_reset(&m, 0x00000abc);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_TYPE);

    om_test_make_plain_audio(frame, 7);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_test_session_reset(&m, 0x00000abc);
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, 10000, 0) == OM_MESH3_OK);
    expect_rx_frame_rejected(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, OM_MESH3_ERR_POSITION);
}

/* Removing either early self-audio guard must fail before any peer, output
 * or relay mutation. Origin remains local even when a foreign relay sent it. */
static void test_self_audio_rejected_before_work(void)
{
    const uint8_t types[] = {MESH_PACKET_AUDIO_ORIGIN, MESH_PACKET_AUDIO_RELAY};
    const uint16_t groups[] = {MESH_OPEN_MESH_SCOPE_ID, MESH3_WILDCARD_GROUP_ID};
    const uint32_t local = 0x01000abc;
    const OMMesh3Admit admit = {.local25 = local};
    for (unsigned t = 0; t < 2; ++t) {
        for (unsigned g = 0; g < 2; ++g) {
            for (unsigned own_hop = 0; own_hop < 2; ++own_hop) {
                OMMesh3 m, before;
                OMMesh3In in = {0};
                OMMesh3AudioOut heard, untouched;
                OMMesh3Header decoded;
                uint8_t frame[MESH3_PROTECTED_FRAME_SIZE];
                om_test_session_reset(&m, local);
                m.capabilities = OM_CAP_AUDIO_RELAY;
                memcpy(&before, &m, sizeof m);
                memset(&heard, 0xa5, sizeof heard);
                memcpy(&untouched, &heard, sizeof heard);
                in.hdr = om_test_audio_header(own_hop ? 0x00a1b2c3 : local,
                                  own_hop ? local : 0x00a1b2c3,
                                  t ? 1 : 0, types[t], 1);
                in.hdr.group_id = groups[g];
                in.counter23 = 7;
                om_test_make_plain_audio(frame, 7);
                CHECK(om_header_encode(&in.hdr, frame) == OM_MESH3_OK);
                CHECK(om_rx_admit(frame, sizeof frame, &admit, &decoded)
                      == OM_MESH3_ERR_SELF);
                /* NULL key proves the rejection precedes decryption. */
                CHECK(om_rx_frame(&m, NULL, frame, sizeof frame, 10000, &heard)
                      == OM_MESH3_ERR_SELF);
                CHECK(memcmp(&m, &before, sizeof m) == 0);
                CHECK(memcmp(&heard, &untouched, sizeof heard) == 0);
                CHECK(om_rx(&m, &in, &heard) == OM_MESH3_ERR_SELF);
                CHECK(memcmp(&m, &before, sizeof m) == 0);
                CHECK(memcmp(&heard, &untouched, sizeof heard) == 0);
            }
            /* The other family with the same low 24 bits is a different pod. */
            OMMesh3 m;
            OMMesh3In in = {0};
            OMMesh3AudioOut heard;
            OMMesh3Header decoded;
            uint8_t frame[MESH3_PROTECTED_FRAME_SIZE];
            om_test_session_reset(&m, local);
            in.hdr = om_test_audio_header(0x00000abc, 0x00a1b2c3, t ? 1 : 0, types[t], 1);
            in.hdr.group_id = groups[g];
            om_test_make_plain_audio(frame, 7);
            CHECK(om_header_encode(&in.hdr, frame) == OM_MESH3_OK);
            CHECK(om_rx_admit(frame, sizeof frame, &admit, &decoded) == OM_MESH3_OK);
            CHECK(om_rx(&m, &in, &heard) == OM_MESH3_OK);
            CHECK(heard.origin25 == 0x00000abc);
            OMMesh3Admit inspector = {.local25 = OM_MESH3_NO_LOCAL_ID};
            in.hdr.origin25 = local;
            CHECK(om_header_encode(&in.hdr, frame) == OM_MESH3_OK);
            CHECK(om_rx_admit(frame, sizeof frame, &inspector, &decoded) == OM_MESH3_OK);
        }
    }
}

static void test_rx_frame_audio_position_gate_precedes_integrity(void)
{
    OMMesh3 m;
    OMMesh3Key aes;
    OMMesh3AudioOut heard;
    uint8_t frame[MESH3_PROTECTED_FRAME_SIZE];
    uint32_t last = MESH3_RECORD_COUNTER_MASK - 1u;

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    om_test_session_reset(&m, 0x00000abc);

    om_test_make_plain_audio(frame, last);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(om_rx_frame(&m, &aes, frame, sizeof frame, 10000, &heard) == OM_MESH3_OK);

    om_test_make_plain_audio(frame, last);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[20] ^= 1;
    expect_rx_frame_rejected(&m, &aes, frame, sizeof frame, OM_MESH3_ERR_POSITION);

    om_test_make_plain_audio(frame, MESH3_RECORD_COUNTER_MASK);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(om_rx_frame(&m, &aes, frame, sizeof frame, 10000, &heard) == OM_MESH3_OK);

    om_test_make_plain_audio(frame, last);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[20] ^= 1;
    expect_rx_frame_rejected(&m, &aes, frame, sizeof frame, OM_MESH3_ERR_POSITION);

    om_test_make_plain_audio(frame, 0);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(om_rx_frame(&m, &aes, frame, sizeof frame, 10000, &heard) == OM_MESH3_OK);
}

static void test_rx_frame_link_ed_full_keeps_tx_sequence(void)
{
    OMMesh3 m;
    OMMesh3Key aes;
    uint8_t frame[MESH3_OUTER_HEADER_SIZE + MESH_PHY_FCS_SIZE];
    uint8_t i;

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    om_test_session_reset(&m, 0x00000abc);
    for (i = 0; i < OM_MESH3_TX_QUEUE_CAP; i++)
        m.q[i].used = 1;
    m.tx_seq = 7;
    make_link_ed_request(frame, m.local25);
    expect_rx_frame_rejected(&m, &aes, frame, sizeof frame, OM_MESH3_ERR_FULL);
}

static void test_public_clear_control_events(void)
{
    static const uint8_t group_body[] = {0x34, 0x12};
    static const uint8_t device_body[] = {1, 2, 3, 4, 5, 6};
    static const uint8_t ed_body[] = {37};
    static const struct {
        uint8_t type;
        const uint8_t *body;
        uint8_t body_length;
        uint32_t target;
    } cases[] = {
        {MESH_PACKET_GROUP_ID_ADVERTISEMENT, group_body, sizeof group_body,
         MESH3_BROADCAST_COMPRESSED_NODE_ID},
        {MESH_PACKET_GROUP_ID_RESPONSE, group_body, sizeof group_body,
         MESH3_BROADCAST_COMPRESSED_NODE_ID},
        {MESH_PACKET_DEVICE_ADDRESS_REQUEST, NULL, 0,
         MESH3_BROADCAST_COMPRESSED_NODE_ID},
        {MESH_PACKET_DEVICE_ADDRESS_RESPONSE, device_body, sizeof device_body, 0xabc},
        {MESH_PACKET_LINK_ED_REQUEST, NULL, 0, 0xabc},
        {MESH_PACKET_LINK_ED_RESPONSE, ed_body, sizeof ed_body, 0xabc},
    };
    OMMeshStorage storage;
    OMMesh *mesh = NULL;
    OMConfig config = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 0xabc,
        .capabilities = OM_CAP_LINK_ED_RESPONSE,
        .key = om_test_dummy_key,
        .key_length = sizeof om_test_dummy_key,
    };
    uint8_t psdu[MESH3_OUTER_HEADER_SIZE + MESH_DEVICE_ADDRESS_BODY_SIZE
                 + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE];
    OMRxMetadata metadata = {.ed = 75, .ed_valid = true};
    OMReceiveEvent event;
    OMTx tx;
    size_t i;

    CHECK(om_mesh_init(&storage, &config, &mesh) == OM_OK);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        size_t length = make_clear_control_psdu(cases[i].type, cases[i].body,
                                                cases[i].body_length,
                                                cases[i].target, psdu);
        CHECK(om_mesh_receive_psdu(mesh, psdu, length, 1000, &metadata, &event)
              == OM_OK);
        CHECK(event.kind == OM_RECEIVE_CONTROL);
        CHECK(event.control.header.type == cases[i].type);
        CHECK(event.control.header.body_length == cases[i].body_length);
        CHECK(memcmp(event.control.body, cases[i].body, cases[i].body_length) == 0);
        if (cases[i].type == MESH_PACKET_LINK_ED_REQUEST) {
            CHECK(om_mesh_take_tx(mesh, &tx));
            CHECK(tx.kind == MESH_PACKET_LINK_ED_RESPONSE);
            CHECK(tx.control_body[0] == metadata.ed);
        } else {
            CHECK(!om_mesh_take_tx(mesh, &tx));
        }
    }

    /* Clear-control target forms are canonical and therefore rejectable before
     * application dispatch. */
    CHECK(om_mesh_receive_psdu(mesh, psdu,
                               make_clear_control_psdu(MESH_PACKET_DEVICE_ADDRESS_REQUEST,
                                                       NULL, 0, 0xabc, psdu),
                               1000, &metadata, &event) == OM_ERR_FORMAT);
    CHECK(om_mesh_receive_psdu(mesh, psdu,
                               make_clear_control_psdu(MESH_PACKET_LINK_ED_REQUEST,
                                                       NULL, 0,
                                                       MESH3_BROADCAST_COMPRESSED_NODE_ID,
                                                       psdu),
                               1000, &metadata, &event) == OM_ERR_FORMAT);
}

static void test_replay_admit_skips_self_and_position(void)
{
    OMMesh3Key aes;
    OMMesh3 m;
    OMMesh3Header hdr;
    OMMesh3Admit cfg = { .local25 = 0x00000abc, .known_origin = 0, .last_position = 0 };
    uint8_t frame[MESH3_AUDIO_PHR_LENGTH];
    uint32_t incoming;

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    om_test_make_plain_audio(frame, 5);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    om_header_decode(frame, &hdr);
    hdr.origin25 = cfg.local25;
    om_header_encode(&hdr, frame);
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_SELF);
    cfg.replay_admit = 1;
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_OK);

    om_test_make_plain_audio(frame, 5);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    incoming = mesh3_audio_position(5, MESH3_AUDIO_CODEC_FRAMES_PER_RECORD);
    cfg.known_origin = 1;
    cfg.last_position = incoming;
    cfg.replay_admit = 0;
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_ERR_POSITION);
    cfg.replay_admit = 1;
    CHECK(om_rx_admit(frame, MESH3_PROTECTED_FRAME_SIZE, &cfg, &hdr) == OM_MESH3_OK);

    om_init(&m, cfg.local25, 0, 0);
    om_test_make_plain_audio(frame, 5);
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, 1000, 0) == OM_MESH3_OK);
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, 2000, 0) == OM_MESH3_ERR_POSITION);
    m.replay_admit = 1;
    CHECK(om_rx_frame(&m, &aes, frame, MESH3_PROTECTED_FRAME_SIZE, 3000, 0) == OM_MESH3_OK);
}

void om_test_mesh3_rx(void)
{

    RUN_TEST(test_rx_admit);

    RUN_TEST(test_replay_admit_skips_self_and_position);

    RUN_TEST(test_rx_frame_audio_boundary);

    RUN_TEST(test_rx_frame_rejections_leave_state_unchanged);

    RUN_TEST(test_self_audio_rejected_before_work);

    RUN_TEST(test_rx_frame_audio_position_gate_precedes_integrity);

    RUN_TEST(test_rx_frame_link_ed_full_keeps_tx_sequence);

    RUN_TEST(test_public_clear_control_events);

}
