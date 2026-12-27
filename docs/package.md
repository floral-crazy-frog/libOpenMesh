# Package Definition

The package version is `1.0.0`. The public major/minor API and `om_version()`
report `1.0`. Use the public header that accompanies the linked library.
API versioning does not certify complete on-air compatibility.

The package contains the C11 library, one public header, CMake, ESP-IDF
and SiFli SCons integration, an example, deterministic tests and an English
protocol specification.
The [file manifest](provenance.json) lists package-relative paths and SHA-256
digests; the manifest excludes itself.

Code, tests, examples, build files and documentation outside `spec/` are MIT.
Original text under `spec/` is CC BY 4.0. Third-party material retains its
respective rights. Raw captures, audio, production keys, proprietary firmware,
private measurement datasets and build outputs are excluded.

The [README](../README.md) defines the build, installation and integration
contract. [Integration limits](../spec/openmesh-specification.md#14-integration-limits)
and [evidence](../spec/evidence.md) define the supported interoperability scope.
