# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(openmesh_example LANGUAGES C)
find_package(libopenmesh 1.0 CONFIG REQUIRED)
add_executable(openmesh_example main.c)
target_link_libraries(openmesh_example PRIVATE openmesh)
