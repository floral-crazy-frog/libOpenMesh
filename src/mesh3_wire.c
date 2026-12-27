/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "openmesh_internal.h"
#include "openmesh_contract.h"

#include <string.h>

static const uint8_t sbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16
};

static uint8_t xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ ((x >> 7) * 0x1b));
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t prefix24(const uint8_t *frame)
{
    return (uint32_t)frame[17] | ((uint32_t)frame[18] << 8) | ((uint32_t)frame[19] << 16);
}

static uint8_t family_msb(uint32_t id25)
{
    return (id25 & MESH3_NODE_ID_FAMILY_BIT) ? MESH3_NODE_ID_FAMILY_1_MSB : MESH3_NODE_ID_FAMILY_0_MSB;
}

static void xor_ks(const uint8_t ks[16], uint8_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        p[i] ^= ks[i & 15];
}

static int topology_len_ok(uint8_t n)
{
    return n == 0
        || (n <= MESH3_TOPOLOGY_BODY_MAX_SIZE && n >= 6 && (n - 3) % 3 == 0);
}

int om_mesh3_clear_control_body_length(uint8_t type, uint8_t *out)
{
    uint8_t body_length;

    assert(out);
    if (!out)
        return OM_MESH3_ERR_ARG;
    switch (type) {
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE:
        body_length = MESH_GROUP_ID_CONTROL_BODY_SIZE;
        break;
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
    case MESH_PACKET_LINK_ED_REQUEST:
        body_length = 0;
        break;
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
        body_length = MESH_DEVICE_ADDRESS_BODY_SIZE;
        break;
    case MESH_PACKET_LINK_ED_RESPONSE:
        body_length = MESH_LINK_ED_BODY_SIZE;
        break;
    default:
        return OM_MESH3_ERR_TYPE;
    }
    *out = body_length;
    return OM_MESH3_OK;
}

int om_mesh3_clear_control_header_valid(const OMMesh3Header *header)
{
    assert(header);
    if (!header)
        return OM_MESH3_ERR_ARG;
    switch (header->type) {
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE:
        return header->group_id == MESH3_WILDCARD_GROUP_ID
            ? OM_MESH3_OK : OM_MESH3_ERR_SCOPE;
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
        if (header->group_id != MESH_OPEN_MESH_SCOPE_ID)
            return OM_MESH3_ERR_SCOPE;
        return header->target25 == MESH3_BROADCAST_COMPRESSED_NODE_ID
            && (header->flags & MESH3_OUTER_BROADCAST_FLAG)
            ? OM_MESH3_OK : OM_MESH3_ERR_FORMAT;
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
    case MESH_PACKET_LINK_ED_REQUEST:
    case MESH_PACKET_LINK_ED_RESPONSE:
        if (header->group_id != MESH_OPEN_MESH_SCOPE_ID)
            return OM_MESH3_ERR_SCOPE;
        return header->target25 != MESH3_BROADCAST_COMPRESSED_NODE_ID
            && !(header->flags & MESH3_OUTER_BROADCAST_FLAG)
            ? OM_MESH3_OK : OM_MESH3_ERR_FORMAT;
    default:
        return OM_MESH3_ERR_TYPE;
    }
}

static void mix_column(uint8_t *c)
{
    uint8_t a = c[0], b = c[1], d = c[2], e = c[3];
    uint8_t x = (uint8_t)(a ^ b ^ d ^ e);
    c[0] ^= (uint8_t)(x ^ xtime((uint8_t)(a ^ b)));
    c[1] ^= (uint8_t)(x ^ xtime((uint8_t)(b ^ d)));
    c[2] ^= (uint8_t)(x ^ xtime((uint8_t)(d ^ e)));
    c[3] ^= (uint8_t)(x ^ xtime((uint8_t)(e ^ a)));
}

static void sub_shift(const uint8_t *s, uint8_t *t)
{
    t[0] = sbox[s[0]];
    t[4] = sbox[s[4]];
    t[8] = sbox[s[8]];
    t[12] = sbox[s[12]];
    t[1] = sbox[s[5]];
    t[5] = sbox[s[9]];
    t[9] = sbox[s[13]];
    t[13] = sbox[s[1]];
    t[2] = sbox[s[10]];
    t[6] = sbox[s[14]];
    t[10] = sbox[s[2]];
    t[14] = sbox[s[6]];
    t[3] = sbox[s[15]];
    t[7] = sbox[s[3]];
    t[11] = sbox[s[7]];
    t[15] = sbox[s[11]];
}

uint16_t om_crc16_xmodem(const uint8_t *data, size_t len)
{
    uint16_t crc = 0;

    assert(data || len == 0);
    while (len--) {
        unsigned b;
        crc ^= (uint16_t)*data++ << 8;
        for (b = 0; b < 8; b++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
    }
    return crc;
}

uint16_t om_transmit_age(uint32_t elapsed_us)
{
    uint32_t ticks = elapsed_us / 10u + ((elapsed_us % 10u) + 21u) / 10u;
    return ticks > 0xffffu ? 0xffffu : (uint16_t)ticks;
}

uint16_t om_phy_fcs(const uint8_t *data, size_t len)
{
    uint16_t fcs = 0;

    assert(data || len == 0);
    for (size_t i = 0; i < len; ++i) {
        fcs ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            fcs = (fcs >> 1) ^ ((fcs & 1) ? 0x8408 : 0);
    }
    return fcs;
}

int om_psdu_unwrap(const uint8_t *frame, size_t psdu_len, size_t *record_len)
{
    OMMesh3Header hdr;
    assert(frame && record_len);
    if (!frame || !record_len) return OM_MESH3_ERR_ARG;
    if (psdu_len < MESH3_OUTER_HEADER_SIZE + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE
        || psdu_len > 127) return OM_MESH3_ERR_LENGTH;
    om_header_decode(frame, &hdr);
    size_t length = MESH3_OUTER_HEADER_SIZE + (size_t)hdr.body_length;
    if (psdu_len != length + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE)
        return OM_MESH3_ERR_LENGTH;
    if (om_phy_fcs(frame, psdu_len)) return OM_MESH3_ERR_CRC;
    uint16_t expected = (uint16_t)frame[length] | ((uint16_t)frame[length + 1] << 8);
    if (om_crc16_xmodem(frame, length) != expected) return OM_MESH3_ERR_CRC;
    *record_len = length;
    return OM_MESH3_OK;
}

uint32_t om_airtime_us(uint8_t us_per_byte, uint8_t body_length)
{
    return (uint32_t)us_per_byte
        * (MESH3_OUTER_HEADER_SIZE + body_length + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE);
}

uint32_t om_backproject_us(uint32_t rx_us, uint16_t age_10us, uint32_t airtime_us)
{
    uint32_t age_us = age_10us ? (uint32_t)age_10us * 10u : 0u;
    return rx_us - age_us - airtime_us;
}

int om_header_decode(const uint8_t raw[MESH3_OUTER_HEADER_SIZE], OMMesh3Header *out)
{
    uint32_t w2, w5;
    assert(raw && out);
    if (!raw || !out)
        return OM_MESH3_ERR_ARG;
    out->flags = raw[0];
    w2 = rd_le32(raw + 2);
    out->group_id = (uint16_t)(raw[1] | ((w2 & 0x3f) << 8));
    out->origin25 = (w2 >> 6) & 0x1ffffffu;
    w5 = rd_le32(raw + 5);
    out->previous_hop25 = (w5 >> 7) & 0x1ffffffu;
    out->target25 = ((uint32_t)raw[9] | ((uint32_t)raw[10] << 8) | ((uint32_t)raw[11] << 16)
        | ((uint32_t)(raw[12] & MESH3_TARGET_ID_TAIL_MASK) << 24));
    if (out->flags & MESH3_OUTER_BROADCAST_FLAG)
        out->target25 = MESH3_BROADCAST_COMPRESSED_NODE_ID;
    out->body_length = (uint8_t)((raw[12] & MESH3_BODY_LENGTH_MASK) >> MESH3_BODY_LENGTH_SHIFT);
    out->hop = (uint8_t)(raw[13] >> MESH3_HOP_SHIFT);
    out->type = (uint8_t)(raw[13] & MESH3_TYPE_MASK);
    out->sequence = raw[14];
    out->transmit_age_10us = (uint16_t)(raw[15] | ((uint16_t)raw[16] << 8));
    return OM_MESH3_OK;
}

int om_header_encode(const OMMesh3Header *in, uint8_t raw[MESH3_OUTER_HEADER_SIZE])
{
    uint32_t origin, prev, target, w2;
    uint16_t group;
    assert(in && raw);
    if (!in || !raw)
        return OM_MESH3_ERR_ARG;
    memset(raw, 0, MESH3_OUTER_HEADER_SIZE);
    raw[0] = in->flags;
    group = in->group_id & MESH3_GROUP_ID_MASK;
    origin = in->origin25 & 0x1ffffffu;
    prev = in->previous_hop25 & 0x1ffffffu;
    target = in->target25 & 0x1ffffffu;
    raw[1] = (uint8_t)group;
    w2 = (origin << 6) | (group >> 8);
    raw[2] = (uint8_t)w2;
    raw[3] = (uint8_t)(w2 >> 8);
    raw[4] = (uint8_t)(w2 >> 16);
    raw[5] = (uint8_t)((w2 >> 24) & 0x7f) | (uint8_t)((prev & 1u) << 7);
    raw[6] = (uint8_t)(prev >> 1);
    raw[7] = (uint8_t)(prev >> 9);
    raw[8] = (uint8_t)(prev >> 17);
    raw[9] = (uint8_t)target;
    raw[10] = (uint8_t)(target >> 8);
    raw[11] = (uint8_t)(target >> 16);
    raw[12] = (uint8_t)((target >> 24) & MESH3_TARGET_ID_TAIL_MASK)
        | (uint8_t)((in->body_length & MESH3_BODY_LENGTH_VALUE_MASK) << MESH3_BODY_LENGTH_SHIFT);
    raw[13] = (uint8_t)((in->hop << MESH3_HOP_SHIFT) | (in->type & MESH3_TYPE_MASK));
    raw[14] = in->sequence;
    raw[15] = (uint8_t)in->transmit_age_10us;
    raw[16] = (uint8_t)(in->transmit_age_10us >> 8);
    return OM_MESH3_OK;
}

int om_aes_input(
    const uint8_t raw[MESH3_OUTER_HEADER_SIZE],
    uint32_t counter23,
    uint8_t out[MESH3_AES_INPUT_SIZE]
) {
    uint32_t origin25, origin_low, group;
    assert(raw && out);
    if (!raw || !out || counter23 > MESH3_RECORD_COUNTER_MASK)
        return OM_MESH3_ERR_ARG;
    origin25 = (rd_le32(raw + 2) >> 6) & 0x1ffffffu;
    origin_low = origin25 & MESH3_NODE_ID_LOW24_MASK;
    group = (uint32_t)raw[1] | ((uint32_t)(raw[2] & 0x3f) << 8);
    out[0] = (uint8_t)origin_low;
    out[1] = (uint8_t)(origin_low >> 8);
    out[2] = (uint8_t)(origin_low >> 16);
    out[3] = family_msb(origin25);
    out[4] = (uint8_t)group;
    out[5] = (uint8_t)(group >> 8);
    out[6] = (uint8_t)((counter23 >> 16) & 0x7f);
    out[7] = (uint8_t)(counter23 >> 8);
    out[8] = (uint8_t)counter23;
    out[9] = raw[14];
    out[10] = MESH3_AES_DOMAIN_CONSTANT;
    out[11] = raw[13];
    if (raw[0] & MESH3_OUTER_BROADCAST_FLAG) {
        out[12] = (uint8_t)(MESH3_AES_BROADCAST_TARGET >> 24);
        out[13] = (uint8_t)(MESH3_AES_BROADCAST_TARGET >> 16);
        out[14] = (uint8_t)(MESH3_AES_BROADCAST_TARGET >> 8);
        out[15] = (uint8_t)MESH3_AES_BROADCAST_TARGET;
    } else {
        uint32_t target25 = rd_le32(raw + 9) & 0x1ffffffu;
        uint32_t target_low = target25 & MESH3_NODE_ID_LOW24_MASK;
        out[12] = family_msb(target25);
        out[13] = (uint8_t)(target_low >> 16);
        out[14] = (uint8_t)(target_low >> 8);
        out[15] = (uint8_t)target_low;
    }
    return OM_MESH3_OK;
}

int om_mesh3_key_expand(OMMesh3Key *key_state, const uint8_t raw_key[16])
{
    uint8_t *rk;
    unsigned i;
    uint8_t rc = 1;
    assert(key_state && raw_key);
    if (!key_state || !raw_key)
        return OM_MESH3_ERR_ARG;
    rk = key_state->round_keys;
    memcpy(rk, raw_key, 16);
    for (i = 16; i < 176; i += 4) {
        uint8_t t0 = rk[i - 4], t1 = rk[i - 3], t2 = rk[i - 2], t3 = rk[i - 1];
        if ((i & 15) == 0) {
            uint8_t x = t0;
            t0 = (uint8_t)(sbox[t1] ^ rc);
            t1 = sbox[t2];
            t2 = sbox[t3];
            t3 = sbox[x];
            rc = xtime(rc);
        }
        rk[i] = (uint8_t)(rk[i - 16] ^ t0);
        rk[i + 1] = (uint8_t)(rk[i - 15] ^ t1);
        rk[i + 2] = (uint8_t)(rk[i - 14] ^ t2);
        rk[i + 3] = (uint8_t)(rk[i - 13] ^ t3);
    }
    return OM_MESH3_OK;
}

int om_mesh3_key_init(OMMesh3KeyStorage *storage, const uint8_t raw_key[16],
                      OMMesh3Key **out)
{
    OMMesh3Key *key_state;
    int status;

    assert(storage && raw_key && out);
    if (!storage || !raw_key || !out)
        return OM_MESH3_ERR_ARG;
    memset(storage, 0, sizeof *storage);
    key_state = (OMMesh3Key *)storage;
    status = om_mesh3_key_expand(key_state, raw_key);
    if (status != OM_MESH3_OK)
        return status;
    *out = key_state;
    return OM_MESH3_OK;
}

void om_mesh3_key_encrypt_block(
    const OMMesh3Key *key_state,
    const uint8_t in[MESH3_AES_INPUT_SIZE],
    uint8_t out[MESH3_AES_INPUT_SIZE]
) {
    uint8_t s[16], t[16];
    const uint8_t *rk;
    int r, i;

    assert(key_state && in && out);
    rk = key_state->round_keys;
    for (i = 0; i < 16; i++)
        s[i] = (uint8_t)(in[i] ^ rk[i]);
    rk += 16;
    for (r = 1; r < 10; r++) {
        sub_shift(s, t);
        for (i = 0; i < 16; i += 4)
            mix_column(t + i);
        for (i = 0; i < 16; i++)
            s[i] = (uint8_t)(t[i] ^ rk[i]);
        rk += 16;
    }
    sub_shift(s, t);
    for (i = 0; i < 16; i++)
        out[i] = (uint8_t)(t[i] ^ rk[i]);
}

static int audio_keystream(const OMMesh3Key *key_state, const uint8_t *frame,
                           uint8_t ks[16])
{
    uint8_t ain[MESH3_AES_INPUT_SIZE];
    int rc = om_aes_input(frame, prefix24(frame) & MESH3_RECORD_COUNTER_MASK, ain);
    if (rc != OM_MESH3_OK)
        return rc;
    om_mesh3_key_encrypt_block(key_state, ain, ks);
    return OM_MESH3_OK;
}

int om_protect_audio(const OMMesh3Key *key_state,
                     uint8_t frame[MESH3_PROTECTED_FRAME_SIZE])
{
    uint8_t ks[MESH3_AES_INPUT_SIZE];
    uint16_t crc;
    int rc;
    assert(key_state && frame);
    if (!key_state || !frame)
        return OM_MESH3_ERR_ARG;
    frame[19] |= 0x80;
    crc = om_crc16_xmodem(frame + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE, MESH3_PAYLOAD_SIZE);
    frame[116] = (uint8_t)crc;
    frame[117] = (uint8_t)(crc >> 8);
    rc = audio_keystream(key_state, frame, ks);
    if (rc != OM_MESH3_OK)
        return rc;
    xor_ks(ks, frame + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE, MESH3_PROTECTED_DATA_SIZE);
    return OM_MESH3_OK;
}

int om_unprotect_audio(const OMMesh3Key *key_state,
                       uint8_t frame[MESH3_PROTECTED_FRAME_SIZE])
{
    uint8_t ks[MESH3_AES_INPUT_SIZE];
    uint16_t crc, got;
    int rc;
    assert(key_state && frame);
    if (!key_state || !frame)
        return OM_MESH3_ERR_ARG;
    if (!(prefix24(frame) & MESH3_RECORD_PROTECTED_FLAG))
        return OM_MESH3_ERR_PROTECT;
    rc = audio_keystream(key_state, frame, ks);
    if (rc != OM_MESH3_OK)
        return rc;
    xor_ks(ks, frame + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE, MESH3_PROTECTED_DATA_SIZE);
    crc = om_crc16_xmodem(frame + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE, MESH3_PAYLOAD_SIZE);
    got = (uint16_t)(frame[116] | ((uint16_t)frame[117] << 8));
    return crc == got ? OM_MESH3_OK : OM_MESH3_ERR_CRC;
}

int om_topology_parse(
    const uint8_t *body,
    uint8_t body_len,
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS],
    uint8_t *id_count
) {
    uint32_t bits;
    uint8_t n, i;
    assert(ids && id_count && (body || body_len == 0));
    if (!ids || !id_count)
        return OM_MESH3_ERR_ARG;
    if (body_len == 0) {
        *id_count = 0;
        return OM_MESH3_OK;
    }
    if (!body || !topology_len_ok(body_len))
        return OM_MESH3_ERR_LENGTH;
    n = (uint8_t)((body_len - MESH3_TOPOLOGY_BODY_PREFIX_SIZE) / 3);
    bits = (uint32_t)body[0] | ((uint32_t)body[1] << 8) | ((uint32_t)body[2] << 16);
    for (i = 0; i < n; i++) {
        const uint8_t *p = body + MESH3_TOPOLOGY_BODY_PREFIX_SIZE + 3 * i;
        uint32_t low = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
        ids[i] = low | (((bits >> i) & 1u) << 24);
    }
    *id_count = n;
    return OM_MESH3_OK;
}

int om_topology_build(
    const uint32_t *ids,
    uint8_t id_count,
    uint8_t *body,
    uint8_t *body_len
) {
    uint32_t bits = 0;
    uint8_t i;
    assert(body_len && (!id_count || (ids && body)));
    if (!body_len || (id_count && (!ids || !body)))
        return OM_MESH3_ERR_ARG;
    if (id_count > MESH3_TOPOLOGY_MAX_IDS)
        return OM_MESH3_ERR_LENGTH;
    if (!id_count) {
        *body_len = 0;
        return OM_MESH3_OK;
    }
    for (i = 0; i < id_count; i++) {
        uint32_t id = ids[i];
        uint8_t *p = body + MESH3_TOPOLOGY_BODY_PREFIX_SIZE + 3 * i;
        if (id & MESH3_NODE_ID_FAMILY_BIT)
            bits |= 1u << i;
        p[0] = (uint8_t)id;
        p[1] = (uint8_t)(id >> 8);
        p[2] = (uint8_t)(id >> 16);
    }
    body[0] = (uint8_t)bits;
    body[1] = (uint8_t)(bits >> 8);
    body[2] = (uint8_t)(bits >> 16);
    *body_len = (uint8_t)(MESH3_TOPOLOGY_BODY_PREFIX_SIZE + 3 * id_count);
    return OM_MESH3_OK;
}

int om_rx_admit(
    const uint8_t *frame,
    size_t len,
    const OMMesh3Admit *cfg,
    OMMesh3Header *hdr
) {
    OMMesh3Header local;
    uint16_t group;
    int rc;
    assert(frame && cfg && hdr);
    if (!frame || !cfg || !hdr)
        return OM_MESH3_ERR_ARG;
    if (len < MESH3_OUTER_HEADER_SIZE)
        return OM_MESH3_ERR_LENGTH;
    rc = om_header_decode(frame, &local);
    if (rc != OM_MESH3_OK)
        return rc;
    if ((local.flags & MESH3_FORMAT_FAMILY_MASK) != MESH3_FORMAT_FAMILY_ENCODED)
        return OM_MESH3_ERR_FORMAT;
    if (len < (size_t)MESH3_OUTER_HEADER_SIZE + local.body_length)
        return OM_MESH3_ERR_LENGTH;
    group = local.group_id & MESH3_GROUP_ID_MASK;
    if (group != MESH_OPEN_MESH_SCOPE_ID && group != MESH3_WILDCARD_GROUP_ID)
        return OM_MESH3_ERR_SCOPE;
    /* Audio must never loop back, including records using wildcard scope. */
    if (!cfg->replay_admit
        && cfg->local25 != OM_MESH3_NO_LOCAL_ID
        && (local.origin25 == cfg->local25 || local.previous_hop25 == cfg->local25)
        && (group == MESH_OPEN_MESH_SCOPE_ID
            || local.type == MESH_PACKET_AUDIO_ORIGIN
            || local.type == MESH_PACKET_AUDIO_RELAY))
        return OM_MESH3_ERR_SELF;
    switch (local.type) {
    case MESH_PACKET_AUDIO_ORIGIN:
    case MESH_PACKET_AUDIO_RELAY: {
        uint32_t prefix, incoming;
        if (local.body_length != MESH3_PROTECTED_BODY_SIZE)
            return OM_MESH3_ERR_LENGTH;
        if ((local.flags & MESH3_AUDIO_CODEC_FRAME_COUNT_MASK) != MESH3_AUDIO_CODEC_FRAMES_PER_RECORD)
            return OM_MESH3_ERR_FORMAT;
        prefix = prefix24(frame);
        if (!(prefix & MESH3_RECORD_PROTECTED_FLAG))
            return OM_MESH3_ERR_PROTECT;
        incoming = mesh3_audio_position(
            prefix & MESH3_RECORD_COUNTER_MASK,
            (uint8_t)(local.flags & MESH3_AUDIO_CODEC_FRAME_COUNT_MASK)
        );
        if (!cfg->replay_admit && cfg->known_origin
            && !mesh3_audio_position_is_forward(incoming, cfg->last_position))
            return OM_MESH3_ERR_POSITION;
        break;
    }
    case MESH_PACKET_TOPOLOGY_ADVERTISEMENT:
        if (!topology_len_ok(local.body_length))
            return OM_MESH3_ERR_LENGTH;
        break;
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
    case MESH_PACKET_LINK_ED_REQUEST:
    case MESH_PACKET_LINK_ED_RESPONSE:
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE: {
        uint8_t expected_body_length;

        rc = om_mesh3_clear_control_body_length(local.type, &expected_body_length);
        if (rc != OM_MESH3_OK)
            return rc;
        if (local.body_length != expected_body_length)
            return OM_MESH3_ERR_LENGTH;
        rc = om_mesh3_clear_control_header_valid(&local);
        if (rc != OM_MESH3_OK)
            return rc;
        break;
    }
    default:
        return OM_MESH3_ERR_TYPE;
    }
    *hdr = local;
    return OM_MESH3_OK;
}
