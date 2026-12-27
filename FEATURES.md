# Features and Scope

1. Portable C11 protocol engine for OpenMesh Protocol Version 3.0.
2. One public header, `<openmesh/openmesh.h>`, exposes session, wire,
   protection, topology and channel-scan interfaces with C linkage for C++.
3. Static CMake library with installation and a relocatable `openmesh` target.
4. Deterministic protocol and assertion-contract tests, with installed C11
   and C++11 consumer coverage.
5. Protocol specification covering RF framing, timing, PHY-channel selection,
   integrity layers and known limitations.
6. MIT for code and package documentation outside `spec/`; CC BY 4.0 for
   original specification and evidence-summary text.

7. Audio self-frame rejection in both accepted scopes, relay suppression
   when retained topology is fully covered, and topology queries for sorted
   IDs and strongest direct node.

OpenMesh 2.0 sessions, private Group Mesh coordination, radio drivers and audio
codecs are outside the implemented scope. API versioning does not certify
complete Sena™ interoperability.
