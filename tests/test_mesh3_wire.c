/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

static void append_phy_fcs(uint8_t *frame, size_t content_len)
{
    uint16_t crc=0;
    for(size_t i=0;i<content_len;i++) {
        crc ^= frame[i];
        for(unsigned bit=0;bit<8;bit++) crc=(crc>>1)^((crc&1)?0x8408:0);
    }
    frame[content_len]=(uint8_t)crc;
    frame[content_len+1]=(uint8_t)(crc>>8);
}

static void append_rf_trailers(uint8_t *frame, size_t record_len)
{
    uint16_t crc=om_crc16_xmodem(frame,record_len);
    frame[record_len]=(uint8_t)crc;
    frame[record_len+1]=(uint8_t)(crc>>8);
    append_phy_fcs(frame,record_len+2);
}

static void hex_to_bytes(const char *hex, uint8_t *out, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(hex + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}

static void test_crc16_xmodem(void)
{
    static const uint8_t msg[] = "123456789";
    CHECK(om_crc16_xmodem(msg, 9) == 0x31c3);
    CHECK(om_crc16_xmodem(msg, 0) == 0);
}

static void test_transmit_age(void)
{
    CHECK(om_transmit_age(0) == 2);
    CHECK(om_transmit_age(9) == 3);
    CHECK(om_transmit_age(0xfffe0) == 0xffff);
    CHECK(om_airtime_us(4, MESH3_PROTECTED_BODY_SIZE) == 4u * MESH3_AUDIO_PHR_LENGTH);
    CHECK(om_backproject_us(10000, 0, 480) == 9520);
    CHECK(om_backproject_us(10000, 100, 480) == 8520);
}

static void test_header_roundtrip(void)
{
    OMMesh3Header in = {
        .flags = (uint8_t)(MESH3_FORMAT_FAMILY_ENCODED | 3),
        .group_id = 0x1234,
        .origin25 = 0x00a1b2c3,
        .previous_hop25 = 0x01020304,
        .target25 = 0x01112233,
        .body_length = MESH3_PROTECTED_BODY_SIZE,
        .hop = 3,
        .type = MESH_PACKET_AUDIO_RELAY,
        .sequence = 0x60,
        .transmit_age_10us = 0x1234
    };
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    OMMesh3Header out;
    CHECK(om_header_encode(&in, raw) == OM_MESH3_OK);
    CHECK(om_header_decode(raw, &out) == OM_MESH3_OK);
    CHECK(out.flags == in.flags);
    CHECK(out.group_id == in.group_id);
    CHECK(out.origin25 == in.origin25);
    CHECK(out.previous_hop25 == in.previous_hop25);
    CHECK(out.target25 == in.target25);
    CHECK(out.body_length == in.body_length);
    CHECK(out.hop == in.hop);
    CHECK(out.type == in.type);
    CHECK(out.sequence == in.sequence);
    CHECK(out.transmit_age_10us == in.transmit_age_10us);
    CHECK(raw[13] == 0x61);
}

static void test_broadcast_target_roundtrip(void)
{
    OMMesh3Header in = {
        .flags = MESH3_FORMAT_FAMILY_ENCODED | MESH3_OUTER_BROADCAST_FLAG,
        .origin25 = 0x00123456,
        .previous_hop25 = 0x01123456,
        .target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID,
        .type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT,
    };
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    OMMesh3Header out;

    CHECK(om_header_encode(&in, raw) == OM_MESH3_OK);
    CHECK(om_header_decode(raw, &out) == OM_MESH3_OK);
    CHECK(out.target25 == MESH3_BROADCAST_COMPRESSED_NODE_ID);
}

static void test_rf_psdu_integrity_boundary(void)
{
    uint8_t psdu[127]={0};
    size_t len=999;
    OMMesh3Key aes;
    CHECK(om_mesh3_key_expand(&aes,om_test_dummy_key)==OM_MESH3_OK);
    om_test_make_plain_audio(psdu,7);
    CHECK(om_protect_audio(&aes,psdu)==OM_MESH3_OK);
    append_rf_trailers(psdu,118);
    CHECK(MESH3_AUDIO_PHR_LENGTH==122);
    CHECK(om_airtime_us(8,101)==976);
    CHECK(om_psdu_unwrap(psdu,122,&len)==OM_MESH3_OK && len==118);
    for(size_t n=0;n<122;n++) {
        len=999;
        CHECK(om_psdu_unwrap(psdu,n,&len)==OM_MESH3_ERR_LENGTH && len==999);
    }
    CHECK(om_psdu_unwrap(psdu,123,&len)==OM_MESH3_ERR_LENGTH);
    psdu[121]^=1;len=999;
    CHECK(om_psdu_unwrap(psdu,122,&len)==OM_MESH3_ERR_CRC && len==999);
    psdu[121]^=1;psdu[118]^=1;append_phy_fcs(psdu,120);
    CHECK(om_psdu_unwrap(psdu,122,&len)==OM_MESH3_ERR_CRC && len==999);
    psdu[118]^=1;append_phy_fcs(psdu,120);
    CHECK(om_psdu_unwrap(psdu,122,&len)==OM_MESH3_OK);
    OMMesh3Header h={.flags=MESH3_FORMAT_FAMILY_ENCODED,
                     .type=MESH_PACKET_TOPOLOGY_ADVERTISEMENT,.body_length=6};
    memset(psdu,0,sizeof psdu);
    CHECK(om_header_encode(&h,psdu)==OM_MESH3_OK);
    append_rf_trailers(psdu,23);
    CHECK(om_psdu_unwrap(psdu,27,&len)==OM_MESH3_OK && len==23);
    h.body_length=0;CHECK(om_header_encode(&h,psdu)==OM_MESH3_OK);
    append_rf_trailers(psdu,17);
    CHECK(om_psdu_unwrap(psdu,21,&len)==OM_MESH3_OK && len==17);
}

static void test_aes_input_vectors(void)
{
    OMMesh3Header h;
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    uint8_t got[MESH3_AES_INPUT_SIZE];
    uint8_t want[MESH3_AES_INPUT_SIZE];

    memset(&h, 0, sizeof h);
    h.origin25 = 0x00a1b2c3;
    h.group_id = 0x1234;
    h.target25 = 0x01112233;
    h.hop = 3;
    h.type = MESH_PACKET_AUDIO_RELAY;
    h.sequence = 0x60;
    CHECK(om_header_encode(&h, raw) == OM_MESH3_OK);
    CHECK(om_aes_input(raw, 0x123456, got) == OM_MESH3_OK);
    hex_to_bytes("c3b2a195341212345660c761ce112233", want, 16);
    CHECK(memcmp(got, want, 16) == 0);

    memset(&h, 0, sizeof h);
    h.origin25 = 0x01a1b2c3;
    h.group_id = 0x3fff;
    h.target25 = 0x00010203;
    h.flags = MESH3_OUTER_BROADCAST_FLAG;
    h.sequence = 0x58;
    CHECK(om_header_encode(&h, raw) == OM_MESH3_OK);
    CHECK(om_aes_input(raw, 0x7fffff, got) == OM_MESH3_OK);
    hex_to_bytes("c3b2a1ceff3f7fffff58c7003fffffff", want, 16);
    CHECK(memcmp(got, want, 16) == 0);

    CHECK(om_aes_input(raw, 0x800000, got) == OM_MESH3_ERR_ARG);
}

static void test_aes128_nist(void)
{
    OMMesh3Key aes;
    uint8_t pt[16], ct[16], want[16];
    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    hex_to_bytes("00112233445566778899aabbccddeeff", pt, 16);
    hex_to_bytes("69c4e0d86a7b0430d8cdb78070b4c55a", want, 16);
    om_mesh3_key_encrypt_block(&aes, pt, ct);
    CHECK(memcmp(ct, want, 16) == 0);
}

static void test_protect_roundtrip(void)
{
    OMMesh3Key aes;
    uint8_t frame[MESH3_PROTECTED_FRAME_SIZE];
    uint8_t plain[MESH3_PAYLOAD_SIZE];
    uint8_t ks[16], ain[16];
    uint8_t prefix[3];
    size_t i;
    uint16_t crc;

    CHECK(om_mesh3_key_expand(&aes, om_test_dummy_key) == OM_MESH3_OK);
    om_test_make_plain_audio(frame, 0x10);
    memcpy(plain, frame + 20, MESH3_PAYLOAD_SIZE);
    memcpy(prefix, frame + 17, 3);
    crc = om_crc16_xmodem(plain, MESH3_PAYLOAD_SIZE);

    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(memcmp(frame + 17, prefix, 3) == 0);
    CHECK(om_aes_input(frame, 0x10, ain) == OM_MESH3_OK);
    om_mesh3_key_encrypt_block(&aes, ain, ks);
    for (i = 0; i < MESH3_PAYLOAD_SIZE; i++)
        CHECK(frame[20 + i] == (uint8_t)(plain[i] ^ ks[i & 15]));
    CHECK(frame[116] == (uint8_t)((crc & 0xff) ^ ks[0]));
    CHECK(frame[117] == (uint8_t)((crc >> 8) ^ ks[1]));

    CHECK(om_unprotect_audio(&aes, frame) == OM_MESH3_OK);
    CHECK(memcmp(frame + 20, plain, MESH3_PAYLOAD_SIZE) == 0);
    CHECK(frame[116] == (uint8_t)crc);
    CHECK(frame[117] == (uint8_t)(crc >> 8));

    frame[20] ^= 1;
    CHECK(om_protect_audio(&aes, frame) == OM_MESH3_OK);
    frame[20] ^= 1;
    CHECK(om_unprotect_audio(&aes, frame) == OM_MESH3_ERR_CRC);

    om_test_make_plain_audio(frame, 0x10);
    frame[19] &= (uint8_t)~0x80;
    CHECK(om_unprotect_audio(&aes, frame) == OM_MESH3_ERR_PROTECT);
}

void om_test_mesh3_wire(void)
{

    RUN_TEST(test_crc16_xmodem);

    RUN_TEST(test_transmit_age);

    RUN_TEST(test_header_roundtrip);

    RUN_TEST(test_broadcast_target_roundtrip);

    RUN_TEST(test_rf_psdu_integrity_boundary);

    RUN_TEST(test_aes_input_vectors);

    RUN_TEST(test_aes128_nist);

    RUN_TEST(test_protect_roundtrip);

}
