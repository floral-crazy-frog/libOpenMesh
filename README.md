# libOpenMesh

## Build your own mesh audio intercom

*An announcement from [40C3](https://events.ccc.de/congress/2026/infos/):*

> Celebrating the "Year of the Mesh" (2024-2026), we're finally opening up the OpenMesh protocol, so you can build a compatible intercom around the radio hardware and audio software you choose.

libOpenMesh gives you the missing piece: an open-source protocol engine for low-latency group voice. Use it with your own radio and audio stack, or use the
[protocol specification](spec/openmesh-specification.md) to write your own implementation.

## About libOpenMesh

An audio mesh links nearby radio intercoms so people can talk with low delay;
participating devices can relay voice from one device to another. libOpenMesh
is a portable C library for building near-real-time audio-mesh systems that
exchange OpenMesh Protocol Version 3.0 traffic with compatible
[Sena™](https://www.sena.com/en-us/product/motorcycling/motorcycling-communication/) Open Mesh devices.

For a Sena Open Mesh-compatible build using the documented RF233 setup, use a
[Microchip AT86RF233](https://www.microchip.com/en-us/product/AT86RF233)
2.4 GHz radio transceiver. Configure it for 1 Mbit/s O-QPSK with the RF233
scrambler disabled, as described in the
[RF and hardware requirements](spec/openmesh-specification.md#11-rf-and-hardware-requirements).

The library owns frame validation, AES-derived audio protection, CRC/FCS,
audio admission and relay planning, Type-2 topology, clear-control records,
and channel selection/scan state. It has no OS, radio-driver, audio-codec,
persistence or UI dependency. The caller provides storage, time, randomness,
a 16-byte key, encoded audio and a radio adapter.

The [protocol specification](spec/openmesh-specification.md) covers RF framing,
PHY settings, channel mapping, addressing, timing, topology and relay behavior.
The [library integration guide](spec/openmesh-specification.md#13-libopenmesh-integration)
connects these rules to the radio, audio and scheduling adapters.
The [validation summary](spec/evidence.md) covers host checks, measurements
from a verified receiver setup and their limits. Interoperability with every Sena™ device
and firmware has not been established. The [feature summary](FEATURES.md) and
[package definition](docs/package.md) describe the supported scope and contents.

## Build and test

Requirements: CMake 3.16 or newer and a C11 compiler. Python 3.8 or newer and
a C++11 compiler are used by installed-package tests; neither is a library
runtime dependency.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
(cd build && ctest --output-on-failure)
python3 -m unittest discover -s tests -p test_package.py -v
```

To check API argument contracts with standard C assertions:

```sh
cmake -S . -B build-assertions -DCMAKE_BUILD_TYPE=Release -DOPENMESH_ENABLE_PARAMETER_ASSERTIONS=ON
cmake --build build-assertions
(cd build-assertions && ctest --output-on-failure)
```

## Install and consume

```sh
cmake --install build --prefix "$PWD/install"
cmake -S examples/basic -B build-example -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build-example
./build-example/openmesh_example
```

An external CMake project links the exported static library:

```cmake
find_package(libopenmesh CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE openmesh)
```

All public types, constants, helpers and functions are declared in **one
header**:

```c
#include <openmesh/openmesh.h>
```

The header supports C11 and C++11 consumers. Implementation remains C11.
Private headers under `src/` are not installed. The [basic example](examples/basic/main.c)
initializes a session with a synthetic key and resolves a channel; it performs
no radio transmission. The [consumer tests](tests/test_package.py) exercise
session, wire, key and scan APIs through the same header.

## Supported targets · ESP32 Classic and ESP32-S3

libOpenMesh can be used as an ESP-IDF component from a standalone checkout.
Add the checkout directory to the application's `EXTRA_COMPONENT_DIRS`
and require the component by its directory name, such as `libOpenMesh`.
Both targets share the portable library source list.

Build the standalone protocol test app from the library root with ESP-IDF
activated. Each target has its own build directory and SDK configuration.

```sh
idf.py -C tests/esp-idf -B "$PWD/build-esp32" \
    -D "SDKCONFIG=$PWD/build-esp32/sdkconfig" -D IDF_TARGET=esp32 build
idf.py -C tests/esp-idf -B "$PWD/build-esp32s3" \
    -D "SDKCONFIG=$PWD/build-esp32s3/sdkconfig" -D IDF_TARGET=esp32s3 build
```

With Espressif's `qemu-system-xtensa` on `PATH`, replace `build` with
`qemu --qemu-extra-args='-nic none'` in either command. The existing Mesh-3
suite prints `libOpenMesh Mesh-3: PASS` on success. Both targets were
verified with ESP-IDF v5.3.4 and Espressif QEMU 9.0.0.

## Supported target · SiFli SF32LB52x HCPU

Add the library's SCons group to the SiFli SDK application's project
`SConscript`. The group is selected for `SOC_SF32LB52X` with `BF0_HCPU`.

```python
objs.extend(SConscript(
    "/path/to/libOpenMesh/SConscript", variant_dir="openmesh", duplicate=0,
))
```

With Arm GNU Toolchain and `qemu-system-arm` on `PATH`, run the existing
public API and Mesh-3 suites on the Cortex-M33 AN505 machine.

```sh
cmake -S . -B build-qemu -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=tests/qemu/toolchain.cmake
cmake --build build-qemu
(cd build-qemu && ctest --timeout 20 --output-on-failure)
```

To test the actual SCons objects, configure a fresh build directory with
`-DOPENMESH_QEMU_SDK_OBJECTS=/path/to/sdk-build/openmesh`. Both suites pass
with the objects built by SiFli SDK v2.5.2 for `sf32lb52-lchspi-ulp` using
Arm GCC 14.2.1 and QEMU 11.1.4. The tests cover the existing AES and wire
vectors, RX/TX, scan, topology, session and relay behavior. Radio and timing
validation take place on hardware.

## Integration contract

1. `OMMesh` is opaque. Keep caller-owned aligned `OMMeshStorage` alive for
   the session lifetime. Its fixed capacity is 16 KiB; there is no heap
   allocation. Independent sessions have no shared mutable state.
2. Serialize calls on each session. Supply a microsecond monotonic clock and
   a random callback for live timing. Missing callbacks return zero, useful
   for offline tests but insufficient to advance a real session.
3. Supply a 16-byte key. No production key or proprietary firmware image
   is distributed. Official firmware links, binary key offsets and the key
   fingerprint are documented in the [key identification](spec/openmesh-specification.md#621-key-identification).
   The protection profile is not authenticated encryption.
4. Receive complete PSDUs including PHY FCS with `om_mesh_receive_psdu()`.
   Transmit through `om_mesh_take_tx()` and `om_mesh_encode_tx()`, then report
   the radio outcome. Coordinate the radio's FCS-generation mode with the
   complete encoded PSDU.
5. Each audio payload contains three 32-byte raw Speex Wideband frames. The
   application owns encoding, decoding, PCM playback, mixing and concealment.
6. Runtime capability flags select origination, relay, Link-ED responses and
   Type-2 advertisements. Clear-control values use `OMControl` and
   `om_mesh_submit_control()`; product triggers remain application-owned.
7. A session retains up to 64 topology observations. Each Type-2 body carries
   at most 19 IDs. An unknown origin is ignored when the table is full;
   current records are not evicted. Use `om_mesh_copy_topology_ids()` for
   sorted valid topology IDs and `om_mesh_strongest_direct_node()` to select
   a directly heard node by RSSI.
8. OpenMesh Protocol Version 3.0 selectors 1–6 map to PHY channels 16, 20, 14, 22, 12 and 24 through
   `om_mesh3_selector_to_phy_channel()`. OpenMesh 2.0 sessions and private Group
   Mesh coordination are outside the implemented scope; wire declarations
   remain available for comparison.

## License and origin

Code, tests, examples, build/CI files and package documentation outside
`spec/` are [MIT](LICENSE). Original specification and evidence-summary text
is [CC BY 4.0](LICENSE-SPECIFICATIONS.md). Referenced third-party material is
excluded from these grants.

See [NOTICE.md](NOTICE.md) and the [file manifest](docs/provenance.json).
This independent compatibility project is not affiliated with Sena™.
