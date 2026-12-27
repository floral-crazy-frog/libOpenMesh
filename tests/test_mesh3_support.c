/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

const uint8_t om_test_dummy_key[16] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};

uint32_t om_test_now_us;
uint32_t om_test_random;

static uint32_t test_now(void *context)
{
    (void)context;
    return om_test_now_us;
}

static uint32_t test_random(void *context)
{
    (void)context;
    return om_test_random;
}

void om_test_make_plain_audio(
    uint8_t frame[MESH3_PROTECTED_FRAME_SIZE], uint32_t counter)
{
    OMMesh3Header header;
    size_t i;

    memset(&header, 0, sizeof header);
    header.flags = (uint8_t)(MESH3_FORMAT_FAMILY_ENCODED
        | MESH3_AUDIO_CODEC_FRAMES_PER_RECORD | MESH3_OUTER_BROADCAST_FLAG);
    header.origin25 = 0x00a1b2c3;
    header.previous_hop25 = 0x00a1b2c3;
    header.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    header.body_length = MESH3_PROTECTED_BODY_SIZE;
    header.type = MESH_PACKET_AUDIO_ORIGIN;
    header.sequence = 1;
    memset(frame, 0, MESH3_PROTECTED_FRAME_SIZE);
    om_header_encode(&header, frame);
    counter = (counter & MESH3_RECORD_COUNTER_MASK)
        | MESH3_RECORD_PROTECTED_FLAG;
    frame[17] = (uint8_t)counter;
    frame[18] = (uint8_t)(counter >> 8);
    frame[19] = (uint8_t)(counter >> 16);
    for (i = 0; i < MESH3_PAYLOAD_SIZE; ++i)
        frame[20 + i] = (uint8_t)i;
}

void om_test_session_reset(OMMesh3 *mesh, uint32_t local)
{
    static const OMMesh3Clock clock = {test_now, test_random};

    om_test_now_us = 1000;
    om_test_random = 0;
    om_init(mesh, local, &clock, NULL);
}

OMMesh3Header om_test_audio_header(
    uint32_t origin, uint32_t previous_hop, uint8_t hop, uint8_t type,
    uint8_t sequence)
{
    OMMesh3Header header;

    memset(&header, 0, sizeof header);
    header.flags = (uint8_t)(MESH3_FORMAT_FAMILY_ENCODED
        | MESH3_AUDIO_CODEC_FRAMES_PER_RECORD | MESH3_OUTER_BROADCAST_FLAG);
    header.origin25 = origin;
    header.previous_hop25 = previous_hop;
    header.target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    header.body_length = MESH3_PROTECTED_BODY_SIZE;
    header.hop = hop;
    header.type = type;
    header.sequence = sequence;
    return header;
}

int om_test_feed_audio(OMMesh3 *mesh, const OMMesh3Header *header,
                       uint32_t counter, OMMesh3AudioOut *heard)
{
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    OMMesh3In input;
    size_t i;

    for (i = 0; i < MESH3_PAYLOAD_SIZE; ++i)
        payload[i] = (uint8_t)(counter + i);
    memset(&input, 0, sizeof input);
    input.hdr = *header;
    input.counter23 = counter;
    input.body = payload;
    input.body_len = MESH3_PAYLOAD_SIZE;
    return om_rx(mesh, &input, heard);
}
