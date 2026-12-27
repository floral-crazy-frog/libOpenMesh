# SPDX-License-Identifier: MIT
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m33)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_C_COMPILER arm-none-eabi-gcc CACHE FILEPATH "Arm GNU C compiler")
set(CMAKE_C_FLAGS_INIT
    "-mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard -funsigned-char -fshort-enums -fshort-wchar -fno-strict-aliasing -ffunction-sections -fdata-sections")
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "-nostartfiles --specs=nano.specs --specs=rdimon.specs -Wl,--gc-sections,--no-wchar-size-warning -T \"${CMAKE_CURRENT_LIST_DIR}/an505.ld\"")

find_program(OPENMESH_QEMU_EXECUTABLE qemu-system-arm)
if(NOT OPENMESH_QEMU_EXECUTABLE)
    message(FATAL_ERROR "The Cortex-M33 test toolchain requires qemu-system-arm")
endif()
set(CMAKE_CROSSCOMPILING_EMULATOR "${OPENMESH_QEMU_EXECUTABLE}"
    -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none
    -semihosting-config enable=on,target=native -kernel)
set(OPENMESH_QEMU_AN505 ON)
