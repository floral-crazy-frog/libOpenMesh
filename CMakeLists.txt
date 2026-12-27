# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)

if(COMMAND idf_component_register)
    if(CMAKE_BUILD_EARLY_EXPANSION)
        idf_component_register()
        return()
    endif()

    include(cmake/OpenMeshSources.cmake)
    idf_component_register(SRCS ${OPENMESH_SOURCE_FILES}
        INCLUDE_DIRS "${OPENMESH_PUBLIC_INCLUDE_DIR}")
    target_compile_features(${COMPONENT_LIB} PUBLIC c_std_11)
    if(CONFIG_OPENMESH_PARAMETER_ASSERTIONS)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE OM_ENABLE_PARAMETER_ASSERTIONS=1)
    else()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE NDEBUG)
    endif()
    return()
endif()

project(libopenmesh VERSION 1.0.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)
include(cmake/OpenMeshSources.cmake)

option(OPENMESH_ENABLE_PARAMETER_ASSERTIONS
    "Enable standard C assertions for libOpenMesh API contracts" OFF)

set(openmesh_sources ${OPENMESH_SOURCE_FILES})
if(OPENMESH_QEMU_AN505 AND OPENMESH_QEMU_SDK_OBJECTS)
    set(openmesh_sources)
    foreach(source IN LISTS OPENMESH_SOURCE_FILES)
        get_filename_component(name "${source}" NAME_WE)
        list(APPEND openmesh_sources "${OPENMESH_QEMU_SDK_OBJECTS}/src/${name}.o")
    endforeach()
    set_source_files_properties(${openmesh_sources} PROPERTIES EXTERNAL_OBJECT TRUE)
endif()
add_library(openmesh STATIC ${openmesh_sources})
set_target_properties(openmesh PROPERTIES LINKER_LANGUAGE C)

target_compile_features(openmesh PUBLIC c_std_11)

if(OPENMESH_ENABLE_PARAMETER_ASSERTIONS)
    target_compile_definitions(openmesh PRIVATE OM_ENABLE_PARAMETER_ASSERTIONS=1)
else()
    target_compile_definitions(openmesh PRIVATE NDEBUG)
endif()

target_include_directories(openmesh
    PUBLIC
        $<BUILD_INTERFACE:${OPENMESH_PUBLIC_INCLUDE_DIR}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

if(BUILD_TESTING)
    add_executable(openmesh_public_compile tests/public_compile.c)
    target_link_libraries(openmesh_public_compile PRIVATE openmesh)
    add_test(NAME openmesh_public_compile COMMAND openmesh_public_compile)

    include(tests/Mesh3TestSources.cmake)
    add_executable(openmesh_mesh3 ${OPENMESH_MESH3_TEST_SOURCES})
    target_include_directories(openmesh_mesh3 PRIVATE src)
    target_link_libraries(openmesh_mesh3 PRIVATE openmesh)
    add_test(NAME openmesh_mesh3 COMMAND openmesh_mesh3)

    if(OPENMESH_QEMU_AN505)
        foreach(test_target IN ITEMS openmesh_public_compile openmesh_mesh3)
            target_sources(${test_target} PRIVATE tests/qemu/startup.c)
            set_property(TARGET ${test_target} APPEND PROPERTY LINK_DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/qemu/an505.ld")
        endforeach()
    endif()

    if(OPENMESH_ENABLE_PARAMETER_ASSERTIONS AND NOT OPENMESH_QEMU_AN505)
        add_executable(openmesh_assert_required_argument
            tests/assert_required_argument.c)
        target_link_libraries(openmesh_assert_required_argument PRIVATE openmesh)
        add_test(NAME openmesh_assert_required_argument
            COMMAND "${CMAKE_COMMAND}"
                "-DEXECUTABLE=$<TARGET_FILE:openmesh_assert_required_argument>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_assertion.cmake")
        add_test(NAME openmesh_assert_mesh3_argument
            COMMAND "${CMAKE_COMMAND}"
                "-DEXECUTABLE=$<TARGET_FILE:openmesh_assert_required_argument>"
                -DARGUMENT=mesh3
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_assertion.cmake")
        add_test(NAME openmesh_assert_mesh3_output_argument
            COMMAND "${CMAKE_COMMAND}"
                "-DEXECUTABLE=$<TARGET_FILE:openmesh_assert_required_argument>"
                -DARGUMENT=scan
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_assertion.cmake")
    endif()
endif()

install(TARGETS openmesh EXPORT libopenmeshTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE NOTICE.md LICENSE-SPECIFICATIONS.md
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/libopenmesh)

set(OPENMESH_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/libopenmesh")
configure_package_config_file(
    cmake/libopenmeshConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/libopenmeshConfig.cmake"
    INSTALL_DESTINATION "${OPENMESH_CMAKE_DIR}")
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/libopenmeshConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(EXPORT libopenmeshTargets
    FILE libopenmeshTargets.cmake
    DESTINATION "${OPENMESH_CMAKE_DIR}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/libopenmeshConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/libopenmeshConfigVersion.cmake"
    DESTINATION "${OPENMESH_CMAKE_DIR}")
