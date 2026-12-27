/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>

int openmesh_run_mesh3_tests(void);

void app_main(void)
{
    if (openmesh_run_mesh3_tests() != 0) {
        puts("libOpenMesh Mesh-3: FAIL");
        abort();
    }
    puts("libOpenMesh Mesh-3: PASS");
}
