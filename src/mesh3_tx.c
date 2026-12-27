/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "openmesh_internal.h"

#include <string.h>

int om_tx_encode(const OMMesh3Tx *tx, const OMMesh3Key *key_state,
                      uint8_t *psdu, size_t capacity, size_t *written)
{
    uint8_t frame[127] = {0};
    uint8_t body_len;
    int rc;
    if (!tx || !psdu || !written) return OM_MESH3_ERR_ARG;
    if (tx->kind != tx->hdr.type) return OM_MESH3_ERR_TYPE;
    if (tx->hdr.origin25 > 0x1ffffffu || tx->hdr.previous_hop25 > 0x1ffffffu
        || (tx->hdr.target25 > 0x1ffffffu
            && tx->hdr.target25 != MESH3_BROADCAST_COMPRESSED_NODE_ID)
        || tx->hdr.group_id > MESH3_GROUP_ID_MASK
        || tx->hdr.hop > (MESH3_HOP_MASK >> MESH3_HOP_SHIFT))
        return OM_MESH3_ERR_ARG;

    switch (tx->kind) {
    case MESH_PACKET_AUDIO_ORIGIN:
    case MESH_PACKET_AUDIO_RELAY:
        if (!key_state || tx->counter23 > MESH3_RECORD_COUNTER_MASK)
            return OM_MESH3_ERR_ARG;
        body_len = MESH3_PROTECTED_BODY_SIZE;
        frame[17] = (uint8_t)tx->counter23;
        frame[18] = (uint8_t)(tx->counter23 >> 8);
        frame[19] = (uint8_t)(tx->counter23 >> 16);
        memcpy(frame + MESH3_OUTER_HEADER_SIZE + MESH3_RECORD_PREFIX_SIZE,
               tx->payload, MESH3_PAYLOAD_SIZE);
        break;
    case MESH_PACKET_TOPOLOGY_ADVERTISEMENT:
        if (tx->id_count > MESH3_TOPOLOGY_MAX_IDS) return OM_MESH3_ERR_LENGTH;
        for (uint8_t i = 0; i < tx->id_count; ++i)
            if (tx->ids[i] > 0x1ffffffu) return OM_MESH3_ERR_ARG;
        rc = om_topology_build(tx->ids, tx->id_count,
                                    frame + MESH3_OUTER_HEADER_SIZE, &body_len);
        if (rc != OM_MESH3_OK) return rc;
        break;
    case MESH_PACKET_GROUP_ID_ADVERTISEMENT:
    case MESH_PACKET_GROUP_ID_RESPONSE:
    case MESH_PACKET_DEVICE_ADDRESS_REQUEST:
    case MESH_PACKET_DEVICE_ADDRESS_RESPONSE:
    case MESH_PACKET_LINK_ED_REQUEST:
    case MESH_PACKET_LINK_ED_RESPONSE:
        rc = om_mesh3_clear_control_body_length(tx->kind, &body_len);
        if (rc != OM_MESH3_OK)
            return rc;
        memcpy(frame + MESH3_OUTER_HEADER_SIZE, tx->control_body, body_len);
        break;
    default:
        return OM_MESH3_ERR_TYPE;
    }
    if (tx->hdr.body_length != body_len) return OM_MESH3_ERR_LENGTH;
    size_t record_len = MESH3_OUTER_HEADER_SIZE + body_len;
    size_t length = record_len + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE;
    if (length > capacity) return OM_MESH3_ERR_LENGTH;
    rc = om_header_encode(&tx->hdr, frame);
    if (rc != OM_MESH3_OK) return rc;
    if (tx->kind == MESH_PACKET_AUDIO_ORIGIN || tx->kind == MESH_PACKET_AUDIO_RELAY) {
        rc = om_protect_audio(key_state, frame);
        if (rc != OM_MESH3_OK) return rc;
    }
    /* Reuse the protocol's canonical type/format/scope validation. */
    OMMesh3Admit admit = {.local25 = OM_MESH3_NO_LOCAL_ID};
    OMMesh3Header header;
    rc = om_rx_admit(frame, record_len, &admit, &header);
    if (rc != OM_MESH3_OK) return rc;
    uint16_t crc = om_crc16_xmodem(frame, record_len);
    frame[record_len] = (uint8_t)crc;
    frame[record_len + 1] = (uint8_t)(crc >> 8);
    uint16_t fcs = om_phy_fcs(frame, record_len + MESH3_OUTER_CRC_SIZE);
    frame[length - 2] = (uint8_t)fcs;
    frame[length - 1] = (uint8_t)(fcs >> 8);
    memcpy(psdu, frame, length);
    *written = length;
    return OM_MESH3_OK;
}
