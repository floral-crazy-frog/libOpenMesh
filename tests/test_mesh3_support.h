/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#ifndef OPENMESH_TEST_MESH3_SUPPORT_H
#define OPENMESH_TEST_MESH3_SUPPORT_H

#include "openmesh_internal.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern int om_test_failures;
extern const char *om_test_current_name;
extern const uint8_t om_test_dummy_key[16];
extern uint32_t om_test_now_us;
extern uint32_t om_test_random;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s %s:%d: %s\n", om_test_current_name, \
                __FILE__, __LINE__, #condition); \
        om_test_failures++; \
    } \
} while (0)

#define RUN_TEST(test_function) \
    om_test_run(#test_function, test_function)

void om_test_run(const char *name, void (*test_function)(void));
void om_test_make_plain_audio(
    uint8_t frame[MESH3_PROTECTED_FRAME_SIZE], uint32_t counter);
void om_test_session_reset(OMMesh3 *mesh, uint32_t local);
OMMesh3Header om_test_audio_header(
    uint32_t origin, uint32_t previous_hop, uint8_t hop, uint8_t type,
    uint8_t sequence);
int om_test_feed_audio(OMMesh3 *mesh, const OMMesh3Header *header,
                       uint32_t counter, OMMesh3AudioOut *heard);

void om_test_mesh3_wire(void);
void om_test_mesh3_rx(void);
void om_test_mesh3_tx(void);
void om_test_mesh3_topology(void);
void om_test_mesh3_session(void);
void om_test_mesh3_relay(void);

#endif
