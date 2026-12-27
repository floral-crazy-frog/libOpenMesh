# SPDX-License-Identifier: MIT
get_filename_component(OPENMESH_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(_openmesh_manifest "${CMAKE_CURRENT_LIST_DIR}/OpenMeshSources.list")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_openmesh_manifest}")
file(STRINGS "${_openmesh_manifest}" OPENMESH_SOURCE_FILES)
list(TRANSFORM OPENMESH_SOURCE_FILES PREPEND "${OPENMESH_ROOT_DIR}/")

set(OPENMESH_PUBLIC_INCLUDE_DIR "${OPENMESH_ROOT_DIR}/include")
