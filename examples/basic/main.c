/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include <openmesh/openmesh.h>
#include <stdio.h>

int main(void)
{
    /* Synthetic demonstration key; not a Sena™ key and not an on-air example. */
    static const uint8_t example_key[16] = {0};
    OMMeshStorage storage;
    OMMesh *mesh = NULL;
    OMConfig config = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 1,
        .capabilities = 0,
        .clock = {0},
        .key = example_key,
        .key_length = sizeof example_key
    };
    uint8_t phy_channel = 0;

    if (om_mesh_init(&storage, &config, &mesh) != OM_OK
        || om_mesh3_selector_to_phy_channel(2, &phy_channel) != OM_OK)
        return 1;

    printf("libOpenMesh %s: selector 2 uses PHY channel %u\n",
           om_version(), (unsigned)phy_channel);
    om_mesh_reset(mesh);
    return 0;
}
