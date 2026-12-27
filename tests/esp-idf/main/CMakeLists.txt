# SPDX-License-Identifier: MIT
get_filename_component(openmesh_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
get_filename_component(openmesh_component "${openmesh_root}" NAME)

if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(PRIV_REQUIRES ${openmesh_component})
    return()
endif()

include("${openmesh_root}/tests/Mesh3TestSources.cmake")
idf_component_register(
    SRCS "main.c" ${OPENMESH_MESH3_TEST_SOURCES}
    PRIV_INCLUDE_DIRS "${openmesh_root}/src"
    PRIV_REQUIRES ${openmesh_component})
set_source_files_properties("${openmesh_root}/tests/test_mesh3.c"
    PROPERTIES COMPILE_DEFINITIONS "main=openmesh_run_mesh3_tests")
