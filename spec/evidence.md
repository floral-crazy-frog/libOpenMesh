# Interoperability Results

This summary separates the protocol compatibility model, public host checks
and measured RF results. A model requirement is not, by itself, an
experimental result. The raw measurement datasets are not distributed with
the package, so the reported RF results cannot be reproduced from the
package alone.

## Verified receiver setup

The RF results use a passive AT86RF233 receiver with raw PSDU access at
1 Mbit/s, PHY channel 16 (2.430 GHz), and the RF233 scrambler disabled.
Received frames are checked against their PHY FCS, outer software CRC and,
for protected audio, the inner CRC after deprotection. Speex Wideband
bitstream decoding provides an additional audio-format check.

This setup verifies the measured wire properties below. It does not expose
a sender's internal scheduling, key lifecycle, retry counters or every
RF231 register setting. Product-specific results are labeled separately.

## Validation coverage

| No. | Class | Supported scope | Availability and limit |
| ---: | --- | --- | --- |
| 1 | Public API and host regression source | Wire parsing, bounds, profiles, audio admission, topology, control frames and host edge cases | [openmesh.h](../include/openmesh/openmesh.h) and [test_mesh3.c](../tests/test_mesh3.c) are included; execution requires a C build environment. |
| 2 | Protocol compatibility model | Packet layouts, AES input, relay policy, time conversions, radio configuration and topology scheduling | Defined by the specification and public implementation. RF support is limited to the explicitly measured properties. |
| 3 | Controlled receiver measurements | Audio and topology lengths, integrity layers, the channel-16/1-Mbit/s operating state, topology cadence and relay pairing | Raw datasets are not distributed. |
| 4 | Device/host-interface observations | Channel selectors 1–6, control responses and audio counters | Device logs are not distributed; product and revision coverage is limited. |
| 5 | Key identification | Exact firmware files, key byte offsets and key fingerprint | Official downloads and verification metadata are listed in [key identification](openmesh-specification.md#621-key-identification); key bytes and firmware are not redistributed. |

## RF and audio results

| No. | Property | Supported result | Limit |
| ---: | --- | --- | --- |
| 1 | Integrity-checked sample | 349 PSDUs: 333 audio frames and 16 type-2 topology frames | Finite sample; not a loss-free reception or universal compatibility claim. |
| 2 | Audio integrity and decoding | Outer CRC, PHY FCS, AES deprotection, inner CRC and Speex Wideband decoding are consistent | Offline result; no target-device key provisioning or playback guarantee. |
| 3 | Audio record continuity | 167 contiguous unique records and 166 repeated observations | Does not establish every counter-wrap or packet-loss condition. |
| 4 | Protected audio PSDU | 122 bytes: 118-byte protocol record, two-byte outer CRC and two-byte PHY FCS | Other product formats are outside the demonstrated sample. |
| 5 | Clear type-2 PSDU | 27 bytes with a six-byte body | Other control lengths are specified and host-covered, without on-air support in this dataset. |
| 6 | PHY operating state | 1 Mbit/s on PHY channel 16 (2.430 GHz) | Does not establish fixed frequency, hopping or all device revisions. |
| 7 | Type-2 cadence | Nominal 1.2 seconds; per-origin intervals of 1.199925–1.200101 seconds | Close-phase collision guards lack dynamic validation. |
| 8 | Silent-tail behavior | 50C RF evidence supports 16 stable zero-payload records (960 ms), continuous counters across silence and relaying of the resumed record | Product-specific finding; upstream exact-zero PCM source is unknown. |

## Relay timing results

Two distinct pairing definitions support relay timing. A population of 159
origin-to-first-relay pairs has a last-matching-reception interval of
2.226–5.402 ms (median 3.117 ms) and transmit-age differences of
2.110–5.330 ms (median 3.040 ms). A population of 231 matching-plaintext
origin/hop-one pairs has sniffer arrival separations of 8.963–10.115 ms
(median 9.071 ms).

The metrics include different RF, receiver, airtime and turnaround effects.
They are not interchangeable estimates of the specified pure 2–6-ms or
3.5–7.5-ms contention windows. Neither isolates CPU latency, every RF retry,
collision path or chip-internal CSMA attempt. The specification defines the
[metrics and timing contract](openmesh-specification.md#93-first-relay-contention-window).

## Current limits

1. On-air validation is absent for the 2²³ counter boundary, a 19-ID topology
   body and the 4.75-ms/250-µs topology collision guards.
2. A live Sena™ type-8 response requiring host command `0x4033` is unvalidated;
   the type-10 product-level consumer is unknown.
3. Chip-internal CSMA counters, complete runtime topology expiry and parts
   of the RF/timer latency behavior are uncharacterized.
4. Six-speaker on-air acceptance and jitter/PLC reference behavior are
   unvalidated.
5. Target-device key lifecycle and playback are unvalidated.
6. OpenMesh 2.0 values are comparison-only. OpenMesh 2.0 sessions and Private Group Mesh
   coordination are outside the implementation scope.

Host coverage, the compatibility model and limited RF support do not establish full
compatibility with every Sena™ device or firmware. The complete
[integration limits](openmesh-specification.md#14-integration-limits)
describes the supported implementation and its boundaries.


## Implementation coverage

The following table describes supported behavior and its validation limits.
Host coverage does not certify full on-air compatibility with every Sena™
product or firmware revision. The raw RF datasets are not distributed with the package; see the results above.

| No. | Area | Supported result | Validation limit |
| ---: | --- | --- | --- |
| 1 | PSDU bounds, PHY FCS, outer CRC and trailer removal | Implemented; host and RF evidence | Raw RF data are not distributed. |
| 2 | Header fields, body bounds, type lengths and protection | Implemented; public host coverage | Host parser/admission coverage does not establish every product's behavior. |
| 3 | Selector-to-PHY mapping for channels 1–6 | Specified mapping with runtime support | Hidden remapping across other firmware is unvalidated. |
| 4 | Protected audio, AES input, inner CRC and Speex payload shape | Offline deprotection and decoding supported | Target-device key lifecycle and playback are unvalidated. |
| 5 | Audio position, duplicate handling and counter wrap | Implemented; modulo-2^23 host coverage | An on-air 2^23 boundary crossing is unvalidated. |
| 6 | Relay decision, hop update, re-protection and first-hop delay | Implemented; matching RF plaintext after re-protection | Sniffer arrival separation is not pure contention delay; CSMA attempts are uninstrumented. |
| 7 | Type-2 cadence and 19-ID capacity | Implemented; 1.2-second RF cadence | RF evidence covers one or two advertised IDs; an on-air 19-ID body is unvalidated. |
| 8 | Type-2 A/B collision fold | Specified algorithm and host coverage | Dynamic 4.75-ms and 250-µs guards are unvalidated. |
| 9 | Type-7 request and type-8 receive | Request queue and host receive implemented | A live Sena™ type-8 response requiring command `0x4033` is unvalidated. |
| 10 | Type-9 request and type-10 response | Directed RF response supported | Product-level consumer is unknown. |
| 11 | RF231 ACK/retry and local busy retry | Configuration specified; exact target timing uncharacterized | Chip-internal attempt counters are uninstrumented. |
| 12 | Six speakers and jitter/PLC | Six decoder slots and jitter/PLC behavior specified | Multi-speaker on-air acceptance is unvalidated. |
| 13 | Topology expiry and radio/timer behavior | Time conversions and periodic refresh specified | Runtime expiry, retry and latency characterization is limited. |

OpenMesh 2.0 remains comparison-only, and Private Group Mesh is outside scope.
The [protocol test runner](../tests/test_mesh3.c) registers the
[wire](../tests/test_mesh3_wire.c), [receive](../tests/test_mesh3_rx.c),
[transmit](../tests/test_mesh3_tx.c), [session](../tests/test_mesh3_session.c),
[relay](../tests/test_mesh3_relay.c) and [topology](../tests/test_mesh3_topology.c)
suites.
