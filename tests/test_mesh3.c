/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include "test_mesh3_support.h"

int om_test_failures;
const char *om_test_current_name = "test runner";

void om_test_run(const char *name, void (*test_function)(void))
{
    assert(name);
    assert(test_function);
    om_test_current_name = name;
    test_function();
}

int main(void)
{
    om_test_mesh3_topology();
    om_test_mesh3_wire();
    om_test_mesh3_rx();
    om_test_mesh3_tx();
    om_test_mesh3_session();
    om_test_mesh3_relay();
    if (om_test_failures) {
        fprintf(stderr, "%d checks failed\n", om_test_failures);
        return 1;
    }
    puts("ok");
    return 0;
}
