# SPDX-License-Identifier: MIT
"""Exercise the installed, relocatable package through its single public header."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


PACKAGE = Path(__file__).resolve().parents[1]
CONSUMER = r'''
#include <openmesh/openmesh.h>
#include <string.h>

int main(void)
{
    static const uint8_t message[] = "123456789";
    static const uint8_t dummy_key[16] = {0};
    static const uint8_t zero_aes_ciphertext[16] = {
        0x66, 0xe9, 0x4b, 0xd4, 0xef, 0x8a, 0x2c, 0x3b,
        0x88, 0x4c, 0xfa, 0x59, 0xca, 0x34, 0x2b, 0x2e
    };
    OMMeshStorage storage;
    OMMesh *mesh = NULL;
    OMMesh3KeyStorage key_storage;
    OMMesh3Key *key = NULL;
    OMMesh3ScanStorage scan_storage;
    OMMesh3Scan *scan = NULL;
    OMConfig config;
    OMMesh3Header header;
    OMMesh3Header decoded;
    uint8_t raw[MESH3_OUTER_HEADER_SIZE];
    uint8_t encrypted[16];
    uint8_t phy_channel = 0;
    memset(&config, 0, sizeof config);
    memset(&header, 0, sizeof header);
    config.protocol = OM_PROTOCOL_MESH3;
    config.local_node = 1;
    config.key = dummy_key;
    config.key_length = sizeof dummy_key;
    header.flags = MESH3_FORMAT_FAMILY_ENCODED;
    header.origin25 = 0x01012345;
    header.previous_hop25 = header.origin25;
    header.type = MESH_PACKET_TOPOLOGY_ADVERTISEMENT;
    if (strcmp(om_version(), "1.0") != 0
        || om_crc16_xmodem(message, 9) != 0x31c3
        || om_mesh_init(&storage, &config, &mesh) != OM_OK
        || om_mesh3_key_init(&key_storage, dummy_key, &key) != OM_OK
        || om_mesh3_scan_init(&scan_storage, &scan) != OM_OK
        || om_mesh3_selector_to_phy_channel(2, &phy_channel) != OM_OK
        || phy_channel != 20
        || om_header_encode(&header, raw) != OM_OK
        || om_header_decode(raw, &decoded) != OM_OK
        || decoded.origin25 != 0x01012345)
        return 1;
    om_mesh3_key_encrypt_block(key, dummy_key, encrypted);
    if (memcmp(encrypted, zero_aes_ciphertext, sizeof encrypted) != 0)
        return 1;
    om_mesh_reset(mesh);
    return 0;
}
'''


def run(*args):
    result = subprocess.run(args, capture_output=True, text=True, check=False)
    if result.returncode:
        raise AssertionError(result.stdout + result.stderr)
    return result


class InstalledPackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Retain generated artifacts for diagnosis; never remove user files.
        cls.work = Path(tempfile.mkdtemp(prefix="libopenmesh-package-"))
        build = cls.work / "build"
        prefix = cls.work / "prefix"
        run("cmake", "-S", str(PACKAGE), "-B", str(build),
            "-DBUILD_TESTING=OFF", "-DCMAKE_BUILD_TYPE=Release")
        run("cmake", "--build", str(build))
        run("cmake", "--install", str(build), "--prefix", str(prefix))
        cls.prefix = cls.work / "relocated"
        prefix.rename(cls.prefix)

    def test_header_alone_compiles_and_links_c_and_cpp_apis(self):
        include = self.work / "isolated-include" / "openmesh"
        include.mkdir(parents=True)
        shutil.copyfile(self.prefix / "include/openmesh/openmesh.h",
                        include / "openmesh.h")
        library = next(self.prefix.rglob("libopenmesh.a"))
        for compiler, standard, suffix in (
            (os.environ.get("CC", "cc"), "c11", "c"),
            (os.environ.get("CXX", "c++"), "c++11", "cpp"),
        ):
            with self.subTest(language=standard):
                source = self.work / f"consumer.{suffix}"
                source.write_text(CONSUMER, encoding="utf-8")
                executable = self.work / f"consumer-{standard}"
                run(compiler, f"-std={standard}", "-Wall", "-Wextra", "-Werror",
                    "-I", str(include.parent), str(source), str(library),
                    "-o", str(executable))
                run(str(executable))

    def test_install_exports_exactly_one_public_header(self):
        headers = sorted(path.relative_to(self.prefix / "include").as_posix()
                         for path in (self.prefix / "include").rglob("*.h"))
        self.assertEqual(headers, ["openmesh/openmesh.h"])

    def test_relocated_cmake_target_links_external_consumer(self):
        source = self.work / "cmake-consumer"
        source.mkdir()
        (source / "main.c").write_text(CONSUMER, encoding="utf-8")
        (source / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.16)\n"
            "project(consumer LANGUAGES C)\n"
            "find_package(libopenmesh 1.0 CONFIG REQUIRED)\n"
            "add_executable(consumer main.c)\n"
            "target_link_libraries(consumer PRIVATE openmesh)\n",
            encoding="utf-8")
        build = self.work / "cmake-consumer-build"
        run("cmake", "-S", str(source), "-B", str(build),
            f"-DCMAKE_PREFIX_PATH={self.prefix}")
        run("cmake", "--build", str(build))
        run(str(build / "consumer"))


if __name__ == "__main__":
    unittest.main()
