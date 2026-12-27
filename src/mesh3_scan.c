/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include <openmesh/openmesh.h>

#include "openmesh_contract.h"

#include <string.h>

typedef struct OMMesh3ScanChannel {
    uint32_t valid_frame_count;
    uint8_t rssi_count;
    int16_t rssi_dbm[OM_MESH3_SCAN_RSSI_CAPACITY];
} OMMesh3ScanChannel;

struct OMMesh3Scan {
    OMMesh3ScanChannel channels[OM_MESH3_SCAN_SELECTOR_COUNT];
};

static const uint8_t mesh3_selector_channels[OM_MESH3_SELECTOR_COUNT] = {
    16u, 20u, 14u, 22u, 12u, 24u,
};

_Static_assert(sizeof(OMMesh3Scan) <= OM_MESH3_SCAN_STORAGE_BYTES,
               "OMMesh3ScanStorage is too small for the private scan state");

static int selector_index(uint8_t selector)
{
    return selector >= 1 && selector <= OM_MESH3_SELECTOR_COUNT
        ? (int)selector - 1 : -1;
}

int om_mesh3_selector_to_phy_channel(uint8_t selector, uint8_t *out)
{
    int index = selector_index(selector);

    assert(out);
    if (index < 0 || !out)
        return OM_MESH3_ERR_ARG;
    *out = mesh3_selector_channels[index];
    return OM_MESH3_OK;
}

int om_mesh3_scan_init(OMMesh3ScanStorage *storage, OMMesh3Scan **out)
{
    assert(storage && out);
    if (!storage || !out)
        return OM_MESH3_ERR_ARG;
    memset(storage, 0, sizeof *storage);
    *out = (OMMesh3Scan *)storage;
    return OM_MESH3_OK;
}

size_t om_mesh3_scan_primary_schedule(OMMesh3ScanWindow *out, size_t capacity)
{
    size_t count = capacity < OM_MESH3_SCAN_SELECTOR_COUNT
        ? capacity : OM_MESH3_SCAN_SELECTOR_COUNT;
    size_t i;

    if (!out)
        return 0;
    for (i = 0; i < count; ++i) {
        out[i].selector = (uint8_t)(i + 1);
        (void)om_mesh3_selector_to_phy_channel(out[i].selector,
                                                &out[i].phy_channel);
        out[i].dwell_ms = OM_MESH3_SCAN_DWELL_MS;
        out[i].rate_mbps = OM_MESH3_SCAN_RATE_PRIMARY_MBPS;
    }
    return count;
}

int om_mesh3_scan_should_run_fallback(const OMMesh3Scan *scan,
                                      uint8_t completed_primary_selectors)
{
    size_t i;

    assert(scan);
    if (!scan || completed_primary_selectors != OM_MESH3_SCAN_SELECTOR_COUNT)
        return 0;
    for (i = 0; i < OM_MESH3_SCAN_SELECTOR_COUNT; ++i)
        if (scan->channels[i].valid_frame_count)
            return 0;
    return 1;
}

int om_mesh3_scan_ingest(OMMesh3Scan *scan, uint8_t selector,
                         const uint8_t *psdu, size_t psdu_len,
                         int radio_crc_valid, uint8_t ed)
{
    size_t record_len;
    OMMesh3Admit admission = {.local25 = OM_MESH3_NO_LOCAL_ID};
    OMMesh3Header header;
    OMMesh3ScanChannel *channel;
    int index;

    assert(scan && psdu);
    if (!scan || !psdu || !radio_crc_valid)
        return 0;
    index = selector_index(selector);
    if (index < 0)
        return 0;
    if (om_psdu_unwrap(psdu, psdu_len, &record_len) != OM_MESH3_OK)
        return 0;
    if (om_rx_admit(psdu, record_len, &admission, &header) != OM_MESH3_OK)
        return 0;
    if (header.type == MESH_PACKET_TOPOLOGY_ADVERTISEMENT
        && om_topology_parse(psdu + MESH3_OUTER_HEADER_SIZE, header.body_length,
                             (uint32_t[MESH3_TOPOLOGY_MAX_IDS]){0},
                             (uint8_t[1]){0}) != OM_MESH3_OK)
        return 0;

    channel = &scan->channels[index];
    if (channel->valid_frame_count != UINT32_MAX)
        ++channel->valid_frame_count;
    if (channel->rssi_count < OM_MESH3_SCAN_RSSI_CAPACITY)
        channel->rssi_dbm[channel->rssi_count++] = (int16_t)ed - 94;
    return 1;
}

static int16_t median(const OMMesh3ScanChannel *channel)
{
    int16_t sorted[OM_MESH3_SCAN_RSSI_CAPACITY];
    uint8_t count = channel->rssi_count;
    uint8_t i;

    memcpy(sorted, channel->rssi_dbm, count * sizeof sorted[0]);
    for (i = 1; i < count; ++i) {
        int16_t value = sorted[i];
        uint8_t j = i;

        while (j > 0 && sorted[j - 1] > value) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = value;
    }
    if (count & 1u)
        return sorted[count / 2];
    return (int16_t)(((int32_t)sorted[count / 2 - 1] + sorted[count / 2]) / 2);
}

int om_mesh3_scan_best(const OMMesh3Scan *scan, uint8_t *selector,
                       int16_t *median_rssi_dbm, uint32_t *valid_frame_count)
{
    int best = -1;
    int16_t best_median = 0;
    int i;

    assert(scan && selector && median_rssi_dbm && valid_frame_count);
    if (!scan || !selector || !median_rssi_dbm || !valid_frame_count)
        return 0;
    for (i = 0; i < OM_MESH3_SCAN_SELECTOR_COUNT; ++i) {
        const OMMesh3ScanChannel *channel = &scan->channels[i];
        int16_t current;

        if (!channel->valid_frame_count)
            continue;
        current = median(channel);
        if (best < 0 || current > best_median
            || (current == best_median
                && (channel->valid_frame_count > scan->channels[best].valid_frame_count
                    || (channel->valid_frame_count
                            == scan->channels[best].valid_frame_count
                        && i < best)))) {
            best = i;
            best_median = current;
        }
    }
    if (best < 0)
        return 0;
    *selector = (uint8_t)(best + 1);
    *median_rssi_dbm = best_median;
    *valid_frame_count = scan->channels[best].valid_frame_count;
    return 1;
}
