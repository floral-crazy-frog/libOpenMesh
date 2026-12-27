/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#include <openmesh/openmesh.h>

int main(int argc, char **argv)
{
    static const uint8_t key[16] = {0};
    OMMeshStorage storage;
    OMMesh *mesh = 0;
    OMMesh3Header header;
    OMConfig config = {
        .protocol = OM_PROTOCOL_MESH3,
        .local_node = 1,
        .key = key,
        .key_length = sizeof key,
    };

    if (argc == 2 && argv[1][0] == 'm')
        return om_header_decode(0, &header) == OM_MESH3_ERR_ARG ? 0 : 1;
    if (argc == 2 && argv[1][0] == 's')
        return om_mesh3_selector_to_phy_channel(1, 0) == OM_MESH3_ERR_ARG
            ? 0 : 1;

    /* A debug parameter assertion must terminate before this return. */
    return om_mesh_init(0, &config, &mesh) == OM_ERR_ARG ? 0 : 1;
}
