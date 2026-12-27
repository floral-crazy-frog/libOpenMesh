# OpenMesh Protocol Version 3.0 Specification

Version: 1.0.0<br>
Status: Release specification<br>
Target: OpenMesh Protocol Version 3.0 behavior for Sena™ Open Mesh compatibility

Specification text is licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); see [LICENSE-SPECIFICATIONS.md](../LICENSE-SPECIFICATIONS.md). Code is separately licensed under MIT.

This specification defines the wire format, radio interface, audio format,
timing and state behavior needed to build an OpenMesh Protocol Version 3.0
node. It applies both to independent implementations and to products that
use libOpenMesh through [openmesh/openmesh.h](../include/openmesh/openmesh.h).

## 1. Purpose and Implementation Scope

A compatible node exchanges audio and topology frames with other nodes on
the same user-selected OpenMesh channel, using scope zero. It does not
require private-group creation or a join exchange. OpenMesh 2.0 sessions,
profile negotiation, automatic profile fallback and Private Group Mesh
coordination are outside the implementation scope.

Allocate responsibilities as follows. Relaying encoded audio does not
require a local Speex encoder, decoder or PCM device; those are needed when
originating or playing audio:

| No. | Part | Responsibility | Relevant sections |
| ---: | --- | --- | --- |
| 1 | Radio and hardware adapter | Channel, PHY, frame boundaries, CRC/FCS handling, timestamps and transmit outcomes | [Channel selection](#31-channel-and-scope-are-separate), [integrity trailers](#64-outer-software-crc-and-phy-fcs), [hardware](#11-rf-and-hardware-requirements) |
| 2 | Protocol engine | Header packing, protection, admission, topology, relay and control state | Sections 4–6 and 8–10; [receive/transmit requirements](#12-implementation-requirements) |
| 3 | Audio and application adapter | Speex encoding/decoding, PCM cadence, playout, identity, key loading and product controls | [Audio](#7-audio-encoding-and-position), [library integration](#13-libopenmesh-integration) |

MUST and SHALL identify mandatory behavior; SHOULD identifies recommended
behavior, and MAY identifies an optional feature. All byte offsets are
zero-based. Multi-byte byte order is stated per field. The discriminator in
`hop_and_type` is called the **packet type**.

## 2. Protocol Profiles

OpenMesh 2.0 and OpenMesh Protocol Version 3.0 share product terminology, but they are different wire profiles. OpenMesh 2.0 is included here only for comparison and is not implemented by libOpenMesh.

| No. | Property | OpenMesh Protocol Version 3.0 | OpenMesh 2.0 legacy |
|---:|---|---:|---:|
| 1 | outer-header size | 17 bytes | 20 bytes |
| 2 | node-ID representation | packed 25-bit IDs | full 32-bit IDs |
| 3 | hop/type split | 3/5 bits | 4/4 bits |
| 4 | codec frames per RF audio record | 3 | 2 |
| 5 | encoded bytes per codec frame | 32 | 42 |
| 6 | encoded audio payload | 96 bytes | 84 bytes |
| 7 | Sena™ audio protocol frame | 118 bytes (`MESH3_PROTECTED_FRAME_SIZE`) | 108 bytes (`MESH2_AUDIO_FRAME_SIZE`) |
| 8 | RF audio PSDU length, carried in PHR | 122 bytes: 118 + 2-byte outer software CRC + 2-byte PHY FCS | 110 bytes; comparison only |
| 9 | ordinary RF audio duration | 60 ms | 40 ms |
| 10 | payload protection | required for audio types 0 and 1 | absent in PlusMesh v2.4 |
| 11 | relay quality window | 16 events | 32 events |
| 12 | relay fallback budget | 50 records | 75 records |
| 13 | topology IDs scanned by relay | 19 | 24 |
| 14 | input hop limit | relay only when hop is below 4 | same limit |
| 15 | clear byte-0 format family | value 1 in bits 7:4 (`0x10`) | value 1 in bits 7:5 (`0x20`) |

The protected audio PSDU is 122 bytes: 118 protocol bytes, a two-byte
outer software CRC and a two-byte PHY FCS. The 120-byte record-plus-CRC
length excludes the PHY FCS and must not be used as the PHR value.
`MESH3_AUDIO_PHR_LENGTH` specifies 122. See section 6.4.

Profile selection is local configuration, not an on-air negotiation. Switching between profiles, including any reset or reload behavior, is outside the library contract.

Use the OpenMesh Protocol Version 3.0 column for this implementation. OpenMesh 2.0
values are comparison-only and do not define a second supported profile.

## 3. OpenMesh Channel and Addressing

### 3.1 Channel and Scope Are Separate

Normal OpenMesh uses a 14-bit header scope value of zero. This field is not the
user-visible OpenMesh channel.

The public library selector is one-based, from 1 through 6. Use
`om_mesh3_selector_to_phy_channel()` to obtain the PHY channel. Selector zero
is invalid. A zero-based selector used by another host interface must be
converted before calling the public API.

| No. | User channel / library selector | PHY channel | Center frequency |
| ---: | ---: | ---: | ---: |
| 1 | 1 | 16 | 2430 MHz |
| 2 | 2 | 20 | 2450 MHz |
| 3 | 3 | 14 | 2420 MHz |
| 4 | 4 | 22 | 2460 MHz |
| 5 | 5 | 12 | 2410 MHz |
| 6 | 6 | 24 | 2470 MHz |

Configure the radio to the selected PHY channel before processing that
channel's frames. Channel 1 is the default. These values are fixed channel
choices, not a hopping sequence.

The adjacent non-selectable values are PHY channel 18 (2440 MHz) for OpenMesh Protocol Version 3.0
and PHY channel 21 (2455 MHz) for OpenMesh 2.0. These are reserved for
the private Group-Mesh path; they are not additional OpenMesh selectors.

Channel selection is application-owned. A node changing channels must
apply the matching radio configuration; scope zero does not identify or
select a physical channel.

Private Group Mesh instead enables a separate selector, supplies a nonzero
14-bit scope value and uses a dedicated physical channel. That path is not
normal OpenMesh discovery.

### 3.2 OpenMesh Protocol Version 3.0 Compressed Node IDs

The OpenMesh Protocol Version 3.0 outer header packs four logical values into twelve bytes:

| No. | Logical value | Wire representation |
|---:|---|---|
| 1 | scope | 14 bits; zero in normal OpenMesh |
| 2 | origin | 25-bit compressed node ID |
| 3 | previous hop | 25-bit compressed node ID |
| 4 | target | 25-bit compressed node ID |

Compressed bit 24 selects one of two full-ID families: zero expands to MSB
`0x95`, one expands to `0xce`; bits 23:0 are copied unchanged. The
compressor emits zero for a full-ID MSB of `0x95` and one for every other MSB,
so only `0x95xxxxxx` and `0xcexxxxxx` round-trip canonically.
`mesh3_node_id_compress()` and `mesh3_node_id_expand()` implement that family
mapping only. They do not convert the AES broadcast target to the compressed
broadcast constant: `compress(0x3fffffff)` is not
`MESH3_BROADCAST_COMPRESSED_NODE_ID`.

Broadcast AES input writes expanded target `MESH3_AES_BROADCAST_TARGET`
(`0x3fffffff`) when `flags` bit 3 is set and ignores packed target bits for
that field. `MESH3_BROADCAST_COMPRESSED_NODE_ID` (`0x03ffffff`) is the
compressed-broadcast declaration; packing it into the 25-bit target field
follows the same bit layout as any other compressed ID and is not a second
`compress()` path.

Origin remains unchanged across relay. Previous hop identifies the most recent
transmitter and is replaced by each relay. Target is preserved.

### 3.3 Local Device Identity and Node-ID Lifecycle

A sender uses a stable six-byte device identity. Its last four bytes, read
in big-endian order, form the full node ID; the 25-bit family compression in
§ 3.2 produces the wire ID. For the 30K v3.5 compatibility profile, the
six-byte identity corresponds to the Bluetooth address serialized as
`NAP[15:8], NAP[7:0], UAP, LAP[23:16], LAP[15:8], LAP[7:0]`;
the full node ID is `UAP || LAP`. The IEEE OUI `00-01-95` is assigned to
Sena™ Technologies.

Identity assignment and persistence belong to the application. The protocol
provides no automatic collision-recovery exchange. If two active nodes share
an ID, receive-side self-filtering can discard traffic whose origin or
previous-hop ID matches the local ID. A compatible sender MUST use a stable
per-device identity, MUST restrict OpenMesh Protocol Version 3.0 node IDs to
the two canonical families and MUST avoid reusing an existing device identity.
The application owns address persistence and key provisioning; neither is
negotiated by this wire profile.

## 4. OpenMesh Protocol Version 3.0 Outer Header

`Mesh3CompressedOuterHeader` is `MESH3_OUTER_HEADER_SIZE` bytes and remains
clear on the audio path.

| No. | Offset | Size | libOpenMesh field name | Semantics |
|---:|---:|---:|---|---|
| 1 | 0 | 1 | `Mesh3CompressedOuterHeader.flags` | bits 7 through 4 encode format-family value 1; audio bits 0 through 2 encode codec-frame count; bit 3 selects broadcast target handling in the AES-input block |
| 2 | 1 | 11 | `packed_group_origin_previous_and_target_low24` | scope, origin, previous hop and the low 24 target-ID bits |
| 3 | 12 | 1 | `target_tail_and_body_length` | bit 0 completes the 25-bit target ID; bits 7 through 1 encode body length |
| 4 | 13 | 1 | `hop_and_type` | upper 3 bits hop count; lower 5 bits packet type |
| 5 | 14 | 1 | `sequence` | global modulo-256 TX sequence; copied into the AES input |
| 6 | 15 | 2 | `transmit_age_10ticks_le` | little-endian elapsed-time correction in 10-µs units; the API field name is retained for source compatibility; zero means no correction |

Audio and topology frames share one local modulo-256 transmit sequence.
The transmit-age field is a full 16-bit little-endian value. Changes to it
require regenerated outer integrity trailers. Use it as the elapsed-time
correction when calculating the record-origin timestamp.

Every OpenMesh Protocol Version 3.0 builder writes
`MESH3_FORMAT_FAMILY_VALUE` into byte-0 bits 7 through 4. The RF receive
validator extracts the same field with `MESH3_FORMAT_FAMILY_MASK` and rejects
values other than 1 before forwarding the frame. This clear marker identifies
the frame layout; it does not negotiate the local protocol profile. The host
selects OpenMesh 2.0 or OpenMesh Protocol Version 3.0 before reception, and a family mismatch causes a drop
without automatic fallback.

Body length is decoded as:

~~~c
body_length = (target_tail_and_body_length & MESH3_BODY_LENGTH_MASK) >>
              MESH3_BODY_LENGTH_SHIFT;
~~~

The clear-control builder inserts its caller-supplied length into these seven
bits. The audio-origin builder inserts `MESH3_PROTECTED_BODY_SIZE`. Bit 0 is
not a flag: it is the final packed target-ID bit and must be preserved by any
length update. The TX scheduler writes `sequence` from a global byte counter
and increments that counter modulo 256. The topology receiver retains the last
sequence per origin and updates its recent-reception bitmap from modulo-256
sequence gaps.

The trailing 16-bit field is written immediately before selected RF sends:

~~~c
transmit_age_10us =
    min(UINT16_MAX, (timer_delta(reference_time, now) + 21u) / 10u);
~~~

If no reference timestamp is supplied, origin builders leave the field zero.
On receive, a nonzero value is expanded by ten and combined with a
PHY-mode/length-dependent airtime estimate. The sum is subtracted from the RF
receive timestamp with timer-wrap handling. This back-projects a timestamp
across queueing or relay delay. The field is intentionally excluded from the
AES input, allowing the late TX write without deriving a new keystream; the
outer RF CRC is then regenerated. The monotonic time unit is one
microsecond, so the encoded unit is 10 µs.

### 4.1 Time Bases

The compatibility model uses three timing domains; implementations MUST NOT
mix their raw values:

| No. | Domain | Unit | Uses |
| ---: | --- | ---: | --- |
| 1 | monotonic OpenMesh time | 1 µs | transmit age, RF airtime, relay contention thresholds and topology phase |
| 2 | scheduler | 1 ms | timer-slot delays, discovery repetition and control watchdogs |
| 3 | topology maintenance | nominally 20 ms per 320-sample PCM handoff at 16 kHz | topology lifetime and advertisement countdown |

RF airtime slopes are `32/16/8` microseconds per byte at
250/500/1000 kbit/s. Hardware clock selection is platform-specific. The
application must supply clocks with the units and wrap behavior required by
the integration contract. Preserve these units when adapting hardware clocks or task timers.

### 4.2 Observable Timing Contract

Timing is protocol behavior whenever it changes what a peer can receive, when
it can relay, or when playout occurs. A compatible implementation MUST model
the following contracts. Platform-local processing delays matter only when they affect observable
RF, control or audio behavior.

| No. | Timing class | Specified behavior | Implementation requirement |
|---:|---|---|---|
| 1 | direct response | OpenMesh Protocol Version 3.0 `LINK_ED_REQUEST` (type `0x09`) reaches the clear-control handler, which constructs type `0x0a` without entering the relay-contention branch. | Schedule the type-`0x0a` response on the normal immediate transmit path; do not apply the type-`0x01` hop-one delay. Do not add a first-hop relay contention delay to this response. |
| 2 | first-hop relay contention | Only type `0x01` at hop one uses the special queue-side delayed path. Metadata bit 0 selects 2/6-ms or 3.5/7.5-ms threshold families; bit 1 records that a randomized millisecond wake-up was armed. | Preserve the separate first-hop-relay scheduling state. Use a microsecond monotonic age and arm the resulting millisecond bucket as specified in [§ 9.3](#93-first-relay-contention-window). |
| 3 | transmit age | Selected transmit wrappers write `min(0xffff, (elapsed_us + 21) / 10)` immediately before RF transmission; RX back-projects timestamps by 10-µs units plus calculated airtime. | Retain a microsecond reference timestamp through queueing and relay. Write the age field late, preserve it outside AES input, then regenerate the RF CRC. |
| 4 | CCA, retry, and retransmission | RF231 CSMA/CCA, hardware retry configuration, and any local `AUDIO_ORIGIN` retry are distinct mechanisms. | Do not invent a protocol ACK or application retransmit. Keep hardware CCA/retry behavior separate from protocol queue scheduling. |
| 5 | topology maintenance | Collision avoidance uses a 1.2-s phase cycle, 60-ms lead, 250-µs/4.75-ms guard values and 20-ms candidate spacing. In a 250-µs cluster, the local/candidate key order is `(low24, family_bit)` and selects directional clearance side A or B. Lifetime/countdown maintenance advances nominally every 20 ms. | Maintain topology using one wrap-safe microsecond clock plus a distinct 20-ms maintenance step. Preserve the two-sided cluster fold; do not manufacture a persistent group representative. |
| 6 | audio playout | OpenMesh Protocol Version 3.0 records contain three 20-ms Speex frames. Jitter buffering uses 320-sample steps, an 1,280-sample OpenMesh Protocol Version 3.0 margin, native Speex PLC for losses, and resynchronization after more than 20 unsatisfied gets. | Pace decode/playout at 20 ms and preserve the specified jitter/PLC policy; do not derive playout timing from arbitrary task scheduling. |

The adapter must service these timing classes without adding arbitrary
buffering delays. Host-task scheduling does not change a field's specified
time unit or a relay's contention window.

### 4.3 Canonical OpenMesh Protocol Version 3.0 Constants

The public implementation contract is exposed through [`openmesh/openmesh.h`](../include/openmesh/openmesh.h). Values here define the OpenMesh Protocol Version 3.0 compatibility model;
the constant name carries its unit. A conforming scheduler derives compound
periods from these constants rather than copying numeric literals.

| No. | Constant | Value | Meaning |
|---:|---|---:|---|
| 1 | `MESH3_MAINTENANCE_TICK_US` | 20,000 µs | one PCM handoff / topology maintenance step |
| 2 | `MESH3_ADVERT_PERIOD_TICKS` | 60 | maintenance steps per advertisement phase |
| 3 | `MESH3_ADVERT_PHASE_US` | 1,200,000 µs | type-2 collision-avoidance phase |
| 4 | `MESH3_ADVERT_NOMINAL_LEAD_US` | 60,000 µs | preparation before the nominal advertisement deadline |
| 5 | `MESH3_ADVERT_SLOT_SPACING_US` | 20,000 µs | spacing of the seven candidate slots |
| 6 | `MESH3_ADVERT_MAX_SLOT_OFFSET` | 3 | candidate slots on either side of nominal |
| 7 | `MESH3_TOPOLOGY_CLUSTER_GUARD_US` | 250 µs | fold guard; the local/candidate order selects A or B |
| 8 | `MESH3_TOPOLOGY_CLEARANCE_GUARD_US` | 4,750 µs | temporary directional-candidate insertion guard |
| 9 | `MESH3_TOPOLOGY_LIFETIME_TICKS` / `MESH3_TOPOLOGY_LIFETIME_US` | 1,500 / 30,000,000 µs | lifetime in maintenance ticks and derived time |
| 10 | `MESH3_TOPOLOGY_STALE_US` | 60,000,000 µs | local observation staleness limit |
| 11 | `MESH3_PEER_IDLE_TICKS` | 50 | local audio-peer idle limit |
| 12 | `MESH3_AUDIO_JITTER_MARGIN_SAMPLES` | 1,280 | OpenMesh Protocol Version 3.0 playout margin, four PCM frames |
| 13 | `MESH3_AUDIO_JITTER_RESYNC_MISSED_GETS` | 20 | unsatisfied playout gets before resynchronization |
| 14 | `MESH3_RELAY_QUALITY_WINDOW` | 16 | recent-reception events considered by relay |
| 15 | `MESH3_RELAY_FALLBACK_BUDGET` | 50 | records permitted after a qualified relay decision |
| 16 | `MESH3_RELAY_HOP1_DELAY_BUCKET_US` | 1,000 µs | randomized first-hop relay wake-up bucket |
| 17 | `MESH3_RELAY_HOP1_FAMILY_0_MIN_US` / `MESH3_RELAY_HOP1_FAMILY_0_MAX_US` | 2,000 / 6,000 µs | metadata-bit-0-clear first-hop relay window |
| 18 | `MESH3_RELAY_HOP1_FAMILY_1_MIN_US` / `MESH3_RELAY_HOP1_FAMILY_1_MAX_US` | 3,500 / 7,500 µs | metadata-bit-0-set first-hop relay window |

`MESH3_AUDIO_RECORD_MS` is derived as three 20-ms codec frames. The relay
constants are packet-count policy, not timer durations. Product decisions such
as OpenMesh's future silence-suppression policy deliberately do not appear in
this table.

## 5. Packet-Type Registry

Names in this registry are libOpenMesh identifiers.

| No. | Value | Name | Current OpenMesh Protocol Version 3.0 meaning |
|---:|---:|---|---|
| 1 | `0x00` | `AUDIO_ORIGIN` | locally originated protected audio record |
| 2 | `0x01` | `AUDIO_RELAY` | protected audio record rewritten and retransmitted by a relay |
| 3 | `0x02` | `TOPOLOGY_ADVERTISEMENT` | clear variable-length topology body |
| 4 | `0x03` | `TYPE0_HOP_ACK` | OpenMesh 2.0 acknowledgment; excluded from normal OpenMesh Protocol Version 3.0 receive dispatch |
| 5 | `0x05` | `GROUP_ID_ADVERTISEMENT` | private Group-Mesh boundary traffic; not an OpenMesh implementation requirement |
| 6 | `0x06` | `GROUP_ID_RESPONSE` | private Group-Mesh response; not an OpenMesh implementation requirement |
| 7 | `0x07` | `DEVICE_ADDRESS_REQUEST` | bodyless broadcast in configured scope; host-driven response exchange |
| 8 | `0x08` | `DEVICE_ADDRESS_RESPONSE` | addressed six-byte device-address response |
| 9 | `0x09` | `LINK_ED_REQUEST` | addressed bodyless request; receiver measures RF energy |
| 10 | `0x0a` | `LINK_ED_RESPONSE` | one-byte PHY_ED_LEVEL response; its product-level consumer is unspecified |

Type 4 and types `0x0b` through `0x1f` are unassigned. The five-bit type
field represents values through `0x1f`. Normal OpenMesh dispatch handles
0, 1, 2, 7, 8 and 9. Types 5 and 6 belong to the separate private Group-Mesh
scope. A product-level consumer for the type-10 energy response is not
specified.

A compatible OpenMesh Protocol Version 3.0 implementation must not depend on
the OpenMesh 2.0 `TYPE0_HOP_ACK` exchange. Transceiver-level acknowledgment/retry
and local contention scheduling are separate mechanisms.

### 5.1 Canonical Body Lengths and Receive Actions

The receive boundary validates the outer header, CRC and configured 14-bit
scope zero or wildcard `0x3fff`. Scope-zero traffic excludes local origin
and previous-hop IDs. For audio, apply this self-frame check in both
accepted scopes, comparing all 25 ID bits before position checks or
deprotection. A declared body must fit the received frame.

Transmit the canonical body length for each type. Receivers must reject
noncanonical lengths for implemented types before reading any body fields.

| No. | Packet type | Canonical transmitted body | Receive action |
| ---: | --- | --- | --- |
| 1 | `0x00 AUDIO_ORIGIN` | 101 bytes, protected | Exact length, protection flag, position gate and plaintext CRC required; target need not be local. |
| 2 | `0x01 AUDIO_RELAY` | 101 bytes, protected | Same admission rules as type 0; accepted relays may be rewritten and re-protected. |
| 3 | `0x02 TOPOLOGY_ADVERTISEMENT` | 0 or `3+3*N`, `1<=N<=19`, maximum 60 | Accept an empty body or exactly `3+3*N` bytes for 1–19 IDs; reject incomplete entries and non-multiple tails. |
| 4 | `0x03 TYPE0_HOP_ACK` | Unsupported in this profile | Ignored for configured-scope OpenMesh traffic. |
| 5 | `0x04` | Unassigned | No defined OpenMesh consumer. |
| 6 | `0x05 GROUP_ID_ADVERTISEMENT` | 2 clear bytes | Private Group-Mesh only; response policy is outside normal OpenMesh startup. |
| 7 | `0x06 GROUP_ID_RESPONSE` | 2 clear bytes | Private Group-Mesh only; addressed response. |
| 8 | `0x07 DEVICE_ADDRESS_REQUEST` | Empty, clear | Deliver the request to the application; response authorization is application-owned. |
| 9 | `0x08 DEVICE_ADDRESS_RESPONSE` | 6 clear bytes | Requires local target; the application correlates responses with requests. |
| 10 | `0x09 LINK_ED_REQUEST` | Empty, clear | Requires local target and generates a one-byte type-10 response when enabled. |
| 11 | `0x0a LINK_ED_RESPONSE` | 1 clear byte | Product-level consumer unspecified. |
| 12 | `0x0b`..`0x1f` | Unassigned | No defined OpenMesh consumer. |

Protection is packet-class-specific, not a network-wide optional mode. Types
`0x00` and `0x01` carry the three-byte record prefix, require protection flag
bit 23 on receive and set it before transmission. Types `0x02` and
`0x05` through `0x0a` use clear bodies without that prefix, so the protection
flag does not exist in those frame layouts. Types `0x03`, `0x04`, and
`0x0b` through `0x1f` have no supported OpenMesh Protocol Version 3.0 role. This does not imply that flag-clear audio is accepted; it is
explicitly rejected.

Types 7/8 exchange a six-byte device address. The application chooses when
to originate a request and whether to answer one; no proprietary host-command
protocol is required by libOpenMesh. Type 9/10 is an optional addressed
RF-energy diagnostic. A passive receiver may decode and report these types
but MUST NOT send an automatic type-10 response.

A compatible implementation MUST first require
`actual_mesh_bytes >= 17 + declared_body_length`, then require the canonical
length for every implemented packet type. It SHOULD ignore unsupported
types. Truncated copies and unchecked fixed-size reads are invalid parser
behavior, regardless of a peer's tolerance for malformed input.

The exact numeric registry is declared in
[`openmesh/openmesh.h`](../include/openmesh/openmesh.h).

## 6. Protected OpenMesh Protocol Version 3.0 Audio Record

### 6.1 Frame Layout

`Mesh3ProtectedFrame` is `MESH3_PROTECTED_FRAME_SIZE` bytes:

| No. | Offset | Size | Content |
|---:|---:|---:|---|
| 1 | 0 | 17 | `Mesh3CompressedOuterHeader` |
| 2 | 17 | 3 | `Mesh3ProtectedFrame.counter23_and_protection_flag` |
| 3 | 20 | 96 | protected `Mesh3ProtectedFrame.payload` |
| 4 | 116 | 2 | protected `Mesh3ProtectedFrame.crc16_xmodem_le` |

This 118-byte Sena™ frame is what the protected-record parser counts.
The audio RF PSDU is 122 bytes: the record plus a two-byte outer software
CRC and a separate two-byte PHY FCS. Neither trailer belongs to the declared
101-byte body or the AES transform. See section 6.4 for byte coverage;
`MESH3_AUDIO_PHR_LENGTH` includes both RF trailers.

`Mesh3CompressedOuterHeader.target_tail_and_body_length` decodes to
`MESH3_PROTECTED_BODY_SIZE`: `MESH3_RECORD_PREFIX_SIZE` prefix bytes,
`MESH3_PAYLOAD_SIZE` payload bytes and `MESH3_CRC_SIZE` CRC bytes.
`MESH_PACKET_AUDIO_ORIGIN` and `MESH_PACKET_AUDIO_RELAY` are accepted by the
protected-audio receive path only when:

1. decoded body length equals `MESH3_PROTECTED_BODY_SIZE`;
2. `MESH3_RECORD_PROTECTED_FLAG` is set in
   `counter23_and_protection_flag`;
3. the early audio-position gate passes;
4. deprotection succeeds; and
5. CRC-16/XMODEM over plaintext `Mesh3ProtectedFrame.payload` matches.

Flag-clear audio records are rejected, not treated as plaintext.

### 6.2 AES-Derived Transform

The protection profile uses AES-128 in software. One `MESH3_AES_INPUT_SIZE`-
byte `Mesh3AesInputBlock` is encrypted once, and the resulting
`MESH3_AES_INPUT_SIZE`-byte output is repeated cyclically as an XOR keystream
over `MESH3_PROTECTED_DATA_SIZE` (98) payload-plus-CRC bytes. The clear
three-byte counter/protection prefix is included in the declared 101-byte
body but not in the XOR transform. This is not standard multi-block CTR.

| No. | AES-input offset | Size | Value |
|---:|---:|---:|---|
| 1 | 0 | 4 | `Mesh3AesInputBlock.origin_node_id_le`: expanded origin ID |
| 2 | 4 | 2 | `Mesh3AesInputBlock.group_id_le14`: scope, zero in normal OpenMesh |
| 3 | 6 | 3 | `Mesh3AesInputBlock.record_counter23_be`: protection flag excluded |
| 4 | 9 | 1 | `Mesh3AesInputBlock.sequence`: outer-header byte 14 |
| 5 | 10 | 1 | `Mesh3AesInputBlock.domain_constant_c7`: `MESH3_AES_DOMAIN_CONSTANT` (`0xc7`) |
| 6 | 11 | 1 | `Mesh3AesInputBlock.hop_and_type` |
| 7 | 12 | 4 | `Mesh3AesInputBlock.target_node_id_be`, or `MESH3_AES_BROADCAST_TARGET` (`0x3fffffff`) when `flags` bit 3 is set |

The packed previous-hop ID, body-length bits and
`Mesh3CompressedOuterHeader.transmit_age_10ticks_le` are excluded.
`Mesh3AesInputBlock.sequence` and `hop_and_type` are included. A relay may
therefore replace its packed previous-hop ID, preserve the origin sequence and
update the age field without changing those input components; incrementing hop
and changing the type to `MESH_PACKET_AUDIO_RELAY` requires a newly derived
keystream.

The 30K-v3.5/PlusMesh-v2.5 compatibility profile uses one fixed 16-byte
master key with separate TX and RX round-key schedules. The caller supplies the key. No production key material is distributed.

This protection provides confidentiality against an observer without the
shared key. The unkeyed CRC is not a cryptographic message-authentication code.
The repeated keystream construction also means security properties of standard
AES modes must not be attributed to it.

#### 6.2.1 Key Identification

Both official Sena™ firmware images below contain the same fixed 16-byte
AES-128 master key. Offsets are **zero-based absolute byte offsets
from the beginning of the complete downloaded `.img` file**. They are file offsets, not runtime memory addresses.
Each offset identifies the first byte of the 16-byte key.

| No. | Official firmware image | File size (bytes) | Key byte offset (hex; decimal) | Firmware file SHA-256 |
| ---: | --- | ---: | --- | --- |
| 1 | [Sena™ 30K v3.5 (`30K_v3.5-build0.img`)](https://firmware.sena.com/senabluetoothmanager/30K_v3.5-build0.img) | 6,150,540 | `0x5cf8d4`; 6,093,012 | `e326ed13e013e69dba9e6a1989a445e94b22a935b18b2317821ba0bda8a77e92` |
| 2 | [Sena™ +Mesh v2.5 (`PlusMesh-v2.5-build1.img`)](https://firmware.sena.com/senabluetoothmanager/PlusMesh-v2.5-build1.img) | 527,244 | `0x72ad4`; 469,716 | `591635de33c3516e4d017c3a96d67988678a0682a1be0390fc39c27cccab35e0` |

The SHA-256 fingerprint is computed over the **16 raw key bytes**, not over
their hexadecimal text representation:

```text
fbde5ab02cb0b19834a82ca592fb81eccfdbed5e300cc775f1c3e307647ec32a
```

Use the firmware file hash to identify the image and the key fingerprint to
check the 16 bytes at the listed offset. Supply that key to the protocol
engine. The package does not distribute key bytes or firmware images. Key
loading and storage belong to the application; this wire profile defines no
key-discovery, provisioning or rotation exchange.

### 6.3 RF231 AES Boundary

The protection profile contains one AES-derived software transform. It does
not specify a second transceiver-side AES layer. A compatible radio adapter
must pass the already protected PSDU without adding another cryptographic
transform. Hardware AES may accelerate the same specified transform; it must not add
a second encryption stage to the outgoing PSDU.

### 6.4 Outer Software CRC and PHY FCS

The audio PSDU has three integrity layers.
Offsets below are zero-based within the 122-byte audio PSDU:

| No. | Layer | Stored bytes | Input and verification order |
|---:|---|---|---|
| 1 | PHY FCS | 120–121 | transmitted bytes 0–119; check before modifying the received data |
| 2 | outer software CRC-16/XMODEM | 118–119, little endian | transmitted bytes 0–117, including ciphertext; check before deprotection |
| 3 | inner software CRC-16/XMODEM | 116–117, little endian after deprotection | 96 plaintext audio bytes at 20–115; check after deprotection |

The protected record remains 118 bytes; adding the outer software CRC yields
120 bytes of radio input. Adding the PHY FCS yields a 122-byte PSDU and thus
a PHR length value of 122. A type-2 record with a six-byte body is 27 bytes:
`17-byte header + 6-byte body + 2-byte outer CRC + 2-byte PHY FCS`.

At the RF receive boundary, validate and remove the two distinct trailers
before handing the protected record to `om_unprotect_audio`.
At the transmit boundary, the outer software CRC must cover the final wire
header and ciphertext, including any late transmit-age update, before the
radio adds its PHY FCS. An inner CRC alone is insufficient. None of these
unkeyed checks is a cryptographic message-authentication code.

**RX implementation:** `MESH3_AUDIO_PHR_LENGTH` and the OpenMesh Protocol Version 3.0 declarations
specify 122. `om_psdu_unwrap` validates the complete wire frame and
hands only the protected record to the session; `MESH3_PROTECTED_FRAME_SIZE`
remains 118 and the body remains 101 bytes.

**TX implementation:** `om_mesh_encode_tx()` emits a complete PSDU,
including the outer software CRC over the final header and ciphertext and
the PHY FCS. Its audio output is 122 bytes. The adapter must not append these
trailers a second time. A radio configured to generate FCS automatically
must treat the supplied final two bytes according to that radio's buffer
contract. The radio adapter owns frame-buffer writes, PHY configuration and transmit
completion; the library owns the encoded outer CRC and FCS bytes.

## 7. Audio Encoding and Position

The audio compatibility profile uses Speex Wideband and SpeexDSP-style
jitter buffering, with one encoder and six decoder slots. Encoding, decoding
and playout belong to the application, not the library. The profile uses
Speex bitstream version 4, fixed-rate encoding, the codec high-pass filter and
the following configuration:

| No. | Property | OpenMesh Protocol Version 3.0 |
|---:|---|---:|
| 1 | sample rate | 16 kHz |
| 2 | samples per codec frame | 320 |
| 3 | duration per codec frame | 20 ms |
| 4 | encoded bytes per codec frame | 32 |
| 5 | codec frames per RF record | 3 |
| 6 | encoded payload | 96 bytes |
| 7 | ordinary RF record duration | 60 ms |
| 8 | configured codec-rate field | 12,800 |
| 9 | selected public Speex quality | 4 |
| 10 | embedded narrowband submode | 4; 220 bits |
| 11 | wideband high-band submode | 1; 36 bits |
| 12 | total encoded frame | 256 bits |

The submode selection is deterministic. `SPEEX_SET_BITRATE` tries quality
levels from 10 downward and accepts the first rate not exceeding the requested
value. Quality 4 is exactly `(220 + 36) bits / 20 ms = 12,800 bit/s`. The
OpenMesh 2.0 comparison target of 20,500 bit/s rejects quality 6 at 20,600 bit/s and
therefore selects quality 5: narrowband submode 5 plus high-band submode 1,
`300 + 36 = 336` bits or 42 bytes.

The codec settings follow the public Speex bitstream model and define the
encoded frame shape required for interoperable audio.

For each PCM frame, an encoder integration resets one `SpeexBits` object, calls
`speex_encode_int()` and writes the raw bitstream with `speex_bits_write()`.
The writer emits `ceil(nbBits / 8)` bytes in canonical Speex MSB-first bit
order. Both selected modes end exactly on a byte boundary; the transient Speex
terminator is therefore not carried as an extra byte. The caller advances its
encoded-audio ring only when the returned length equals the configured frame
length.

A normal OpenMesh Protocol Version 3.0 transmit worker waits for 96 encoded bytes and copies exactly
three independently reset 32-byte bitstreams, without a length prefix, RTP or
Ogg wrapper, padding or a separate audio-body header:

~~~text
payload[0..31]  = Speex Wideband frame 0
payload[32..63] = Speex Wideband frame 1
payload[64..95] = Speex Wideband frame 2
~~~

Before constructing a locally originated record, select the packed target
from reverse topology information. The following is pseudocode; it does not
expose an additional public C type or function:

~~~text
uint32_t mesh3_select_audio_target(void)
{
    uint32_t candidate[19];
    size_t count = 0;

    for (const Mesh3TopologyRecord *p = topology_head; p; p = p->next) {
        if (contains(p->advertised_node_ids, 19, local_compressed_node_id))
            candidate[count++] = p->origin_compressed25;
    }
    return count ? candidate[random_next_u30() % count]
                 : MESH3_BROADCAST_COMPRESSED_NODE_ID;
}
~~~

The random output sequence is implementation-specific; bit-exact PRNG
output is not required on the wire. The OpenMesh 2.0 comparison rule uses full node
IDs, a 25-entry advertised-ID array and `UINT32_MAX` for no candidate.

The OpenMesh Protocol Version 3.0 audio receive path does not require this selected target
to equal the local node. It uses target in the AES-input block, delivers and
evaluates the audio independently of target equality, and preserves target
during relay. The relay-decision topology test uses origin and previous hop,
not target. The field is therefore a selected reverse-topology peer in the
wire format; it is not a conventional unicast-delivery filter.

The receiver divides the 96-byte payload by the header frame count three and
inserts the three resulting 32-byte frames separately into the per-origin
jitter/decoder path. The four-byte record-index/frame-count word described
below belongs only to OpenMesh 2.0.

Speex VBR, VAD and DTX are disabled; the encoder high-pass filter is
enabled. The silence policy detects an entirely zero 320-sample PCM frame.
After a nonzero frame, it encodes up to 50 consecutive all-zero frames and
suppresses subsequent all-zero frames, corresponding to a one-second
exact-zero tail. A host-controlled transmit gate is independent of this
silence policy.

The source of exact-zero PCM upstream of the encoder is unspecified. Voice triggering and source-side
noise suppression belong to the application, not the packet format; they
must preserve the configured Speex payload shape. Product features such as
Smart Volume Control are not OpenMesh wire requirements.

Suppression occurs before the encoded-audio ring. The TX worker constructs
an origin record only when 96 encoded bytes are available, and the origin
builder increments `counter23` only on construction. Suppressed PCM frames
therefore do not consume record counters: transmission resumes at the next
counter, independently of the silent interval's duration.

A wire record contains three separate 20-ms codec frames, so a single record
may straddle a silence-to-speech transition. Preserve its counter and
plaintext during relay; do not add a relay warm-up interval after silence.

Each of the six decoder/peer slots owns a SpeexDSP jitter buffer. Both modes
use a 320-sample (20-ms) step and concealment size, a 200-packet capacity and a
four-percent maximum late rate. OpenMesh Protocol Version 3.0 additionally sets a 1,280-sample
(80-ms, four-frame) margin; OpenMesh 2.0 leaves the margin at zero. A missing frame
calls `speex_decode_int(decoder, NULL, pcm)` and therefore uses native Speex
PLC for one 20-ms frame. Adaptive delay updates run only while decoder activity
is below 30; the buffer is merely ticked during stronger speech. More than 20
unsatisfied gets cause the next put to reset/resynchronize the jitter buffer.

For audio, `Mesh3CompressedOuterHeader.flags &
MESH3_AUDIO_CODEC_FRAME_COUNT_MASK` is the codec-frame count. The origin
builder writes `MESH3_AUDIO_CODEC_FRAMES_PER_RECORD`. The receiver derives:

~~~text
audio_position =
    record_counter23 * codec_frame_count * 320 samples
~~~

A normal OpenMesh Protocol Version 3.0 record advances 960 samples or 60 ms. Before AES and CRC work,
the receiver consults the six-entry per-origin audio statistics/decoder table:

- an unseen origin passes;
- a known origin passes the signed half-range forward test in
  `mesh3_audio_position_is_forward()`, not unsigned `incoming >= last + 320`;
- ordinary duplicates, older records and sub-frame-forward positions are
  dropped early.

This check has no special-case branch at either counter wrap. The receiver
sign-extends the 23-bit record counter, computes its position in
modulo-`2^32` arithmetic, then accepts a known origin exactly when bit 31 of
`incoming_position - (last_position + 320)` is clear. It is therefore a
half-range forward test, not an unsigned `>=` comparison and not a 23-bit
counter comparison. A compatible implementation SHALL reproduce
`mesh3_audio_position()` and `mesh3_audio_position_is_forward()` from
[`openmesh/openmesh.h`](../include/openmesh/openmesh.h):

~~~c
uint32_t mesh3_audio_position(uint32_t counter23, uint8_t frame_count)
{
    uint32_t signed_counter = counter23 & 0x007fffffu;
    if (signed_counter & 0x00400000u)
        signed_counter |= 0xff800000u;
    return signed_counter * (uint32_t)frame_count * 320u;
}

bool mesh3_audio_position_is_forward(uint32_t incoming, uint32_t last)
{
    return ((incoming - (last + 320u)) & 0x80000000u) == 0;
}
~~~

The sender increments the packed counter modulo `2^23`; the receiver accepts
the normal `0x7fffff → 0` transition when it is the next 60-ms record. It
accepts an apparent forward jump below the signed half-range and rejects a
backward jump or duplicate. Packet loss is handled later by jitter/PLC, not a
packet-level retransmit.

The OpenMesh 2.0 comparison position path is different: it extracts a 24-bit record
index and a three-bit frame count from the first audio-body word, normally
aggregates two frames, and wraps the comparison threshold modulo 0x7fffffff.
Bits 27 through 31 are reserved: the sender masks the record index to
24 bits, sets only bit 25 to encode frame count two and therefore emits those
five bits as zero; the receiver ignores them. A compatible OpenMesh 2.0 serializer
must clear them. That rule and the entire four-byte audio-body prefix must not
be reused for OpenMesh Protocol Version 3.0.

Six decoder slots are used by both mode-selected initializers. The paired
OpenMesh 2.0 and OpenMesh Protocol Version 3.0 playback workers call the corresponding jitter decoder for
all six slots on every 320-sample block and mark each successful result active.
When at least one slot is active, every output sample is formed from all active
speaker samples using a shared signed integer-divisor result, multiplied back
by the active count and saturated to signed 16-bit. This is an approximately
additive mix with integer-rounding loss, not winner-takes-all arbitration. Each
mixed sample is written twice, producing 320 dual-mono stereo frames or 1,280
PCM bytes per playback block.

## 8. Topology Advertisement

Type 0x02 carries a clear body. A locally generated body is either empty or
has exact length 3 + 3 times N for 1 through 19 entries.

| No. | Body offset | Size | Meaning |
|---:|---:|---:|---|
| 1 | 0 | 3 | little-endian bitmap carrying compressed-ID bit 24 for each entry |
| 2 | 3 | 3 times N | low 24 ID bits per entry, little-endian |

Maximum body length is 60 bytes. A compatible implementation should reject
noncanonical lengths, including incomplete ID entries or non-multiple tails.

The sender emits type 0x02 as a broadcast. Both origin and previous
hop are the local compressed node ID, target is
`MESH3_BROADCAST_COMPRESSED_NODE_ID`, and the body may be empty. A pending flag
gates the operation; one queued advertisement clears that flag.

The corresponding setter is part of the periodic OpenMesh maintenance worker.
It initializes and reloads an advertisement countdown to 60, decrements that
countdown once per successful 320-sample PCM handoff, and sets the pending flag
when the countdown reaches a dynamic threshold. At 16 kHz, one maintenance
step is nominally 20 ms and the 60-step cycle is 1.2 s. The normal reload path
clears the threshold to zero. At countdown value three, the scheduler
uses current topology records to recompute the signed countdown threshold. It maps `now + 60 ms` and valid per-origin,
transmit-age-backprojected timestamps into a 1.2-s cycle, then tests up to
seven candidate offsets from -3 through +3 at 20-ms spacing. The established
selection is a maximum of the minimum circular peer clearance; its negation
becomes the signed countdown threshold.

The scheduler's 4.75-ms comparisons directly gate insertion into a temporary
`{origin_id, distance_a,
distance_b}` array, while a separate 250-µs branch folds candidates before the
final search. Its helper returns nonzero exactly when the local ID's ordering
key `(low24, family_bit)` precedes the candidate's; this is deliberately not
the usual numeric order of the packed 25-bit value. For each 250-µs cluster,
that case retains clearance side A and zeroes side B; the converse retains B
and zeroes A. This choice is not stored as, or transmitted as, a group
representative. `libOpenMesh` uses this exact order in its private fold primitive. `libOpenMesh` implements the two-sided temporary accumulator
and strict seven-slot maximin search, including the 4.75-ms insertion guard,
the 250-µs fold guard, and explicit active-side state instead of a spurious
numeric minimum over cleared sides. If upstream PCM delivery stalls, this
maintenance cadence stalls with it.

### 8.1 Directional Candidate Accumulator

The scheduler does not reduce every observed Type-2 phase to one unsigned
distance. For the nominal local phase `n` and an observed direct origin phase
`p`, it carries both directed circular quantities:

```c
distance_a = (n - p) mod MESH3_ADVERT_PHASE_US;
distance_b = (p - n) mod MESH3_ADVERT_PHASE_US;
```

The 4.75-ms test controls whether `{origin_id, distance_a, distance_b}` enters
the temporary candidate set. A separate 250-µs fold resolves contenders using
the local and candidate keys in `(low24, family_bit)` order:

```c
if (local_key_precedes(candidate_key)) {
    keep(distance_a);
    clear(distance_b);
} else {
    clear(distance_a);
    keep(distance_b);
}
```

`clear` marks a directional bound as inactive; it must not substitute `0`
into an ordinary unsigned `min()` calculation. The two retained
directional bounds are then shifted separately for the seven `-3..+3` 20-ms
slots; each slot is scored by its smaller applicable clearance and the strict
maximum wins. The resulting signed slot offset is negated before storage as
the countdown threshold.

A Type-2 planner must maintain the 4.75-ms candidate set, fold only
candidates inside the 250-µs guard, track A and B as separate active minima
and select the strict seven-slot maximin result. Inactive bounds must not
participate as numeric zero.

Consequently, lifetime 1,500 is nominally 30 s and represents 25 nominal
advertisement periods. The `lifetime > 1,375` eligibility rule covers roughly
the first 2.5 s after refresh.

The compatibility model has a local 19-origin topology working set. Each
record carries an origin, a lifetime, sequence/reception history and up to
19 advertised IDs. `libOpenMesh` retains 64 local observations for API export;
that local capacity does not change the 19-ID Type-2 wire body.

A record is emitted only while lifetime is greater than 1,375 and at least
23 of its 32 recent-receive bits are set. Advertisements therefore contain recent, reliable direct observations,
rather than a complete list of network participants.

The bounded runtime sets have different jobs. The compatibility model
retains 19 topology origins and advertises at most 19 IDs per Type-2
body. The implementation retains up to 64 local topology observations but still
advertises at most 19 IDs per Type-2 body. OpenMesh 2.0 retains 24 topology records.
A separate six-record audio-peer table stores position, receive history and
relay fallback state and owns the six decoder/mixer slots.
Sena™'s 30K documentation states that up to six users can talk
simultaneously, that Open Mesh supports a virtually unlimited number of
participants and that private Group Mesh supports up to 24 participants.
Therefore 24 is not an OpenMesh network limit, and neither the 19- nor the
24-entry topology table is an admission list for the whole OpenMesh network.
They are bounded local relay/reachability working sets. The six decoder slots
match the published simultaneous-talker limit, not the number of listeners.

## 9. Relay Semantics

OpenMesh Protocol Version 3.0 audio relay is stateful repackaging:

~~~text
receive
  -> validate class and length
  -> apply forward-position gate
  -> decrypt
  -> verify CRC
  -> evaluate quality and topology
  -> rewrite routing header
  -> derive a new keystream
  -> encrypt and transmit
~~~

It is not blind ciphertext retransmission.

### 9.1 Relay Decision

The relay decision procedure:

1. rejects input hop count 4 or greater;
2. skips relay when every retained valid topology origin is covered;
3. selects a quality threshold based on active topology-record count;
4. applies a per-origin recent-reception quality test;
5. refreshes or consumes a per-origin fallback budget;
6. increments hop;
7. writes `MESH_PACKET_AUDIO_RELAY` to the type bits;
8. replaces the packed previous-hop ID with the local compressed ID;
9. preserves packed origin/target IDs and
   `counter23_and_protection_flag & MESH3_RECORD_COUNTER_MASK`;
10. preserves the origin's outer-header `sequence`; and
11. enqueues plaintext for normal protection and RF transmission.

Every field operation is fixed as follows:

| No. | Wire field | Relay operation |
|---:|---|---|
| 1 | `flags`, including format family, frame count and broadcast bit | preserved |
| 2 | scope/group ID | preserved; normal OpenMesh remains scope zero |
| 3 | origin ID | preserved |
| 4 | previous-hop ID | replaced with the relay's compressed local ID |
| 5 | target ID | preserved |
| 6 | target-tail/body-length byte | preserved, including target bit 24 and declared length 101 |
| 7 | hop bits | incremented once; input hop 4 or greater is not relayed |
| 8 | packet-type bits | forced to `MESH_PACKET_AUDIO_RELAY` |
| 9 | `sequence` | preserved from the origin record |
| 10 | `transmit_age_10ticks_le` | written late in 10-µs units from the retained corrected reference timestamp; zero only when no reference is supplied; API field name retained for compatibility |
| 11 | 23-bit record counter | preserved |
| 12 | protection flag | cleared after successful RX unprotection and set again after TX reprotection |
| 13 | 96-byte plaintext audio and its CRC-16 | preserved; the 98-byte payload-plus-CRC region is transformed with the newly derived keystream |

| No. | Active topology records | Required quality |
|---:|---:|---:|
| 1 | 0 through 4 | 60 percent |
| 2 | 5 through 6 | 70 percent |
| 3 | 7 through 10 | 80 percent |
| 4 | 11 or more | 90 percent |

A topology row is covered if its origin is the audio origin or previous
hop, or its advertised IDs include either one. A nonempty, consistent
table in which every valid row is covered suppresses relay even when a
fallback budget remains. An empty or inconsistent table leaves relay eligible
for the quality and fallback checks.

The quality test uses a 16-event receive window. A relay that passes this
test refreshes its origin’s 50-record fallback budget. An otherwise eligible
relay that fails the quality test consumes one remaining fallback record.
This is packet-count hysteresis, not a timer.

The receive-quality predicate is exact:

```c
required = (int32_t)((float)window * (float)percentage / 100.0f);
passes = popcount(recent_receive_bitmap & window_mask) > required;
```

The conversion truncates toward zero and the comparison is strictly greater.
For the positive percentages used here this means `floor(...) + 1` successful
events are required:

| No. | Protocol window | 60% | 70% | 80% | 90% |
|---:|---:|---:|---:|---:|---:|
| 1 | OpenMesh Protocol Version 3.0: 16 events | 10 | 12 | 13 | 15 |
| 2 | OpenMesh 2.0: 32 events | 20 | 23 | 26 | 29 |

### 9.2 Hop Limit

An origin record starts at hop zero. A node may relay only input hops 0 through
3. A listener may receive hop 4 but may not forward it. The resulting maximum
is four relays and five radio links for a purely linear path.

### 9.3 First-Relay Contention Window

The transmit scheduler gives only `MESH_PACKET_AUDIO_RELAY` with hop one
a special delayed-transmission path. Other packet types and hop values
bypass this branch and proceed to the normal RF transmit path.

The delay policy is queue-side metadata, not a wire-header field. Metadata bit
zero selects one of two timing families. Metadata bit one is set by the worker
after it has armed a randomized wake-up and changes the subsequent threshold
handling.

| No. | Metadata bit 0 | Lower threshold | Outer threshold |
|---:|---:|---:|---:|
| 1 | 0 | 2 ms | 6 ms |
| 2 | 1 | 3.5 ms | 7.5 ms |

First-hop relays contend rather than forwarding the same origin record
immediately. The worker's bucket arithmetic is defined as follows. Let `elapsed_us` be the wrap-safe queue age and
`lower_us/upper_us` the selected row converted to microseconds.
`random_modulo(word, range)` returns a value within a positive range using
a fresh random word:

~~~c
if (elapsed_us >= upper_us)
    transmit_now();
else {
    uint32_t minimum_bucket = elapsed_us < lower_us
        ? ((lower_us - elapsed_us) / 1000u) + 1u
        : 0u;
    uint32_t random_range =
        (upper_us - elapsed_us) - minimum_bucket * 1000u;
    uint32_t delay_ms = minimum_bucket
        + random_modulo(random_word(), random_range) / 1000u;
    queue_timer_after_ms(delay_ms);
    metadata |= 0x02u;
}
~~~

Randomness selects a permitted contention bucket; its distribution and
bit-exact output sequence are implementation-specific. Metadata bit 0 selects
the timing family. Queue age is measured in microseconds, then converted to
the chosen millisecond scheduler delay.

## 10. State Machines

A compatible implementation needs explicit state machines. Packet types alone
are not states.

### 10.1 OpenMesh Protocol Version 3.0 Audio Receive and Relay State Machine

~~~mermaid
stateDiagram-v2
    [*] --> HeaderValidation
    HeaderValidation --> Drop: invalid type, scope, length or self-frame
    HeaderValidation --> PositionGate: type 0 or 1 and length 101
    PositionGate --> Drop: known origin fails signed half-range forward test
    PositionGate --> Deprotect: position accepted
    Deprotect --> Drop: protection flag clear
    Deprotect --> CRCValidation: payload transformed
    CRCValidation --> Drop: CRC mismatch
    CRCValidation --> DeliverAudio: valid plaintext
    DeliverAudio --> RelayDecision
    RelayDecision --> Complete: hop or quality gate fails
    RelayDecision --> RewriteHeader: relay selected
    RewriteHeader --> ProtectTransmit
    ProtectTransmit --> Complete
    Drop --> Complete
~~~

This receive-and-relay machine defines the compatibility contract. Counter wrap is the
signed half-range test in [§ 7](#7-audio-encoding-and-position); a
receive-only implementation stops at `DeliverAudio`. The radio adapter must preserve the scheduling contract while sending the
resulting PSDU.

### 10.2 OpenMesh Topology-Record State Machine

| No. | Current state | Event | Action | Next state |
|---:|---|---|---|---|
| 1 | absent | valid type-2 origin received and capacity available | create record, initialize history and lifetime | active |
| 2 | absent | valid origin received at 19-record capacity | ignore the new origin; no allocation or replacement | absent |
| 3 | active | sequence equals previous plus one modulo 256 | shift history by one, set newest bit, refresh lifetime to 1,500 | active |
| 4 | active | forward modulo gap below 31 | shift history by gap plus one, set newest bit and replace last sequence | active |
| 5 | active | duplicate, old or modulo gap of at least 31 | reset history to one and replace last sequence | active |
| 6 | active | lifetime above 1,375 and history has at least 23 bits | include origin in local advertisement | active and advertised |
| 7 | active | periodic decrement changes lifetime from 1 to 0 | remove record and decrement the record count | absent |
| 8 | any | local topology-send pending flag set | broadcast one type-2 body, then clear the flag | unchanged |

No preceding OpenMesh Protocol Version 3.0 filter rejects duplicate or old topology sequences. The
update helper always refreshes lifetime and stores the incoming sequence; a
non-forward modulo delta of at least 31 resets reception history to one.
Allocation failure has the same externally visible result as a full table:
the unknown origin is ignored. Existing origins continue to refresh at
capacity. One lifetime decrement is one topology-maintenance step: one
successful 320-sample PCM handoff, nominally 20 ms, so 1,500 ticks are
nominally 30 s as in [§ 4.1](#41-time-bases) and [§ 8](#8-topology-advertisement).

### 10.3 Protocol-Profile State Machine

| No. | Current state | Event | Action | Next state |
|---:|---|---|---|---|
| 1 | OpenMesh 2.0 configured | local profile selection | replace packet/codec parameters, select OpenMesh Protocol Version 3.0 handlers and initialize AES schedules | OpenMesh Protocol Version 3.0 configured |
| 2 | OpenMesh Protocol Version 3.0 configured | app selects OpenMesh 2.0 | transition behavior outside this specification | open |
| 3 | OpenMesh Protocol Version 3.0 configured | receive header whose byte-0 family is not 1 | reject before protocol dispatch; do not switch profiles | OpenMesh Protocol Version 3.0 configured |
| 4 | either configured profile | receive traffic from other profile | reject other-profile traffic without negotiation or fallback | unchanged |

This is a local device configuration state machine, not over-the-air protocol
escalation.

### 10.4 Control Exchanges

The following exchanges have distinct roles:

1. Types 5/6 concern Private Group Mesh and are not normal OpenMesh startup
   requirements.
2. Types 7/8 exchange a six-byte identity. The product-level trigger is
   application-owned.
3. Type 9 produces an immediate type-10 RF-energy response when enabled.
   Product-level averaging or display behavior is unspecified.
4. Type 3 ACK belongs to OpenMesh 2.0 and is not a prerequisite for OpenMesh
   Protocol Version 3.0.

These optional diagnostics and product features do not define mesh startup.

## 11. RF and Hardware Requirements

The radio adapter must support the PHY, channel and raw-frame behavior below.
A transceiver's channel frequency alone is insufficient: its modulation,
rate, frame-buffer semantics and integrity handling must also match.

| No. | Hardware/interface requirement | Required behavior |
| ---: | --- | --- |
| 1 | PHY | 2.4-GHz O-QPSK at 1 Mbit/s for the primary profile |
| 2 | Channel selection | Configure the six PHY channels in § 3.1; the application selects the user channel. |
| 3 | Raw frame access | Preserve complete PSDU contents and frame length up to 127 bytes; expose receive timestamps. |
| 4 | CRC/FCS control | Preserve both integrity trailers on receive; coordinate automatic PHY FCS generation with the library's complete PSDU output. |
| 5 | Radio scheduling | Expose accepted, busy and error outcomes; preserve the contention and transmit-age rules. |
| 6 | Clock | Supply a wrap-safe microsecond clock and service protocol deadlines and the 20-ms maintenance cadence. |
| 7 | Audio interface | For audio origination or playout, supply 16-kHz PCM and an application-owned Speex codec; keep codec and playout outside the radio driver. |

AT86RF231 and AT86RF233 require chip-specific configuration. In particular,
the RF233 scrambler must be disabled for this profile; the RF231 has no
`OQPSK_SCRAM_EN` bit. Do not copy one chip's initialization sequence to the
other without adapting the register interface.

The RF231 frame buffer limits an individual PSDU to 127 bytes. The
OpenMesh Protocol Version 3.0 profile has no fragmentation or reassembly layer: protected audio is
one 118-byte protocol frame, the largest topology advertisement is 77 bytes,
and the largest specified clear-control frame is 23 bytes. With
`TRX_CTRL_1.TX_AUTO_CRC_ON=1`, the AT86RF231 PHR length N includes the
two-byte PHY FCS and the radio computes that FCS over the first N-2 octets.
For an OpenMesh Protocol Version 3.0 audio frame, N is 122: 118 protocol bytes, two
outer software CRC bytes and two PHY FCS bytes. The protected-record parser
counts neither trailer. The C profile specifies the 122-byte PSDU as
described in section 6.4. The OpenMesh 2.0 comparison profile has a different record shape and must not be
used to size OpenMesh Protocol Version 3.0 buffers.
The seven-bit body length belongs to exactly one frame. The compatibility
profile defines no fragmentation or reassembly layer: no fragment ID,
continuation flag or cross-frame payload assembly is specified. A compatible
receiver must reject an incomplete or oversized declared record rather than
concatenate RF frames. Framing of a separate host transport or another protocol revision is
outside this on-air specification.

Use the following RF231 configuration as the hardware-adapter profile.
Keep these hardware CCA/retry settings separate from the protocol-level
relay contention algorithm.

| No. | RF231 field | Compatibility setting | Effect |
|---:|---|---:|---|
| 1 | `PHY_TX_PWR.TX_PWR` | 0 | +3 dBm transceiver output before the external front end |
| 2 | `PHY_CC_CCA.CCA_MODE` | 3 | carrier sense and energy detection |
| 3 | `CCA_THRES.CCA_ED_THRES` | 10 | nominal −71 dBm with the RF231 RSSI base value |
| 4 | `CSMA_BE` | `0x53` | minimum BE 3, maximum BE 5 |
| 5 | `XAH_CTRL_0.MAX_CSMA_RETRIES` | 4 | CSMA retry limit 4 |
| 6 | `XAH_CTRL_0.MAX_FRAME_RETRIES` | reset default 3 | keep retry handling in the radio adapter |
| 7 | `TRX_CTRL_1.TX_AUTO_CRC_ON` | 1 | RF231 appends the PHY FCS |
| 8 | `XAH_CTRL_1.AACK_PROM_MODE` | 1 | promiscuous RX-AACK mode |
| 9 | `RX_SYN.RX_PDT_LEVEL` | 1 | receive pre-detection threshold |
| 10 | `IRQ_MASK` | `0x08` | `TRX_END` enabled |
| 11 | `TRX_CTRL_1.PA_EXT_EN` | 1 | enables RF231 external-front-end control |

With `PA_EXT_EN=1`, the RF231 state machine drives `DIG3/DIG4=L/H` during
normal receive service, selecting the external receive/LNA path, and drives
`DIG3/DIG4=H/L` during `TX_BUSY`, selecting the PA path. The CPU therefore
does not time individual packets through a separate GPIO. With
`PA_EXT_EN=0`, both pins are pulled low; this is the prescribed external-FEM
off condition for RF231 and RF233. The exact 30K front-end interconnection,
gain, and antenna matching remain unproven; RFX2401C remains the Sena™ hardware
candidate.

Front-end gain, antenna matching, power supply and board interconnects are
hardware-design responsibilities. They do not change the frame format or
justify adding a protocol ACK, an extra integrity trailer or fragmentation.

## 12. Implementation Requirements

### 12.1 Required Receive Behavior

Before dispatching a received OpenMesh Protocol Version 3.0 record, the RF boundary must check its
complete PSDU length, PHY FCS and outer software CRC, then remove both
trailers as specified in section 6.4. Do not feed either trailer to the
protected-record parser or conflate the outer CRC with the PHY FCS.

An OpenMesh Protocol Version 3.0 receiver must:

1. select the configured OpenMesh Protocol Version 3.0 channel profile explicitly;
2. require byte-0 bits 7 through 4 to equal
   `MESH3_FORMAT_FAMILY_ENCODED`; reject a mismatch without profile fallback;
3. use scope zero for normal OpenMesh;
4. parse `Mesh3CompressedOuterHeader` without C bit-field assumptions;
5. decode packet type from `Mesh3CompressedOuterHeader.hop_and_type &
   MESH3_TYPE_MASK`;
6. decode hop from `Mesh3CompressedOuterHeader.hop_and_type` with
   `MESH3_HOP_SHIFT`;
7. decode body length from `target_tail_and_body_length`
   with `MESH3_BODY_LENGTH_MASK` and `MESH3_BODY_LENGTH_SHIFT`, preserving its
   `MESH3_TARGET_ID_TAIL_MASK` bit;
8. bounds-check the complete frame before body access;
9. apply the type-specific length and protection rules;
10. reject audio carrying the local origin or previous-hop ID in either
    accepted scope, then apply the early per-origin audio-position gate;
11. reproduce the AES-input byte order exactly;
12. transform `MESH3_PROTECTED_DATA_SIZE` payload-plus-CRC bytes with the repeated
    `MESH3_AES_INPUT_SIZE`-byte AES output;
13. validate CRC-16/XMODEM over plaintext `Mesh3ProtectedFrame.payload`;
14. decode `MESH3_AUDIO_CODEC_FRAMES_PER_RECORD` 32-byte codec frames in
    normal audio records; and
15. maintain topology and audio-origin state without dynamic unbounded growth.

### 12.2 Required Transmit Behavior

A transmitting implementation must not be enabled for interoperability until
it can:

1. construct every specified header field byte-exactly;
2. generate the outer-header sequence modulo 256 for local records, preserve
   it on audio relay, and generate unique and wrap-correct record counters;
3. emit raw Speex Wideband bitstream-version-4 quality-4 frames as exactly 32
   bytes and concatenate three independently reset frames per audio record;
4. append the correct plaintext CRC;
5. construct the exact `Mesh3AesInputBlock` and set
   `MESH3_RECORD_PROTECTED_FLAG`;
6. follow the specified channel and contention model, with target-platform
   validation of CCA, retry and timing behavior;
7. implement previous-hop semantics and select an origin-audio target with
   `PRNG % candidate_count` from reverse-topology candidates, with broadcast
   fallback;
8. serialize canonical type-2 topology bodies;
9. repack and re-protect relayed audio rather than forward ciphertext; and
10. append the outer software CRC over the final header and protected record,
    and provide a PHR length that includes both that trailer and the radio's
    PHY FCS (122 bytes for protected audio).

### 12.3 Capacity and Failure Behavior

Compatible code should bound storage for the following local working sets.
The table distinguishes compatibility-model capacities from the library
export capacity; these are local storage capacities, not network-size limits:

| No. | Set | Capacity |
|---:|---|---:|
| 1 | compatibility-model OpenMesh Protocol Version 3.0 topology-origin records | 19 |
| 2 | local OpenMesh Protocol Version 3.0 observations | 64; API/export capacity, with 19 IDs per emitted Type-2 body |
| 3 | advertised IDs per Type-2 body | 19 |
| 4 | OpenMesh 2.0 topology-origin records | 24; local relay/reachability state, not an OpenMesh participant cap |
| 5 | shared audio-peer position/statistics/relay and decoder/mixer records | 6; matches the published simultaneous-talker limit |
| 6 | private-group candidate records (comparison only) | 24; private Group Mesh, not an OpenMesh requirement |

For OpenMesh Protocol Version 3.0 topology records, exhaustion behavior is: an unknown origin
is ignored at capacity or on allocation failure; no eviction occurs. Expired
records are unlinked and freed. Other bounded tables still require their own
explicit failure policies.

## 13. libOpenMesh Integration

Use only [openmesh/openmesh.h](../include/openmesh/openmesh.h). The protocol
engine has no OS, radio-driver or audio-codec dependency. The application
owns hardware access, encoded audio, time, randomness and storage.

### 13.1 Initialization and Ownership

1. Keep caller-owned `OMMeshStorage` alive and unmodified while the session
   is in use. Its fixed size is 16 KiB; there is no heap allocation.
2. Fill `OMConfig` with `OM_PROTOCOL_MESH3`, a compressed 25-bit local node
   ID, a 16-byte key, capability flags and clock/random callbacks, then call
   `om_mesh_init()`.
3. For the 1-Mbit/s PHY, explicitly call
   `om_mesh_set_airtime_us_per_byte(mesh, OM_PHY_AIRTIME_US_PER_BYTE_1MBIT)`.
   The initializer defaults to the 2-Mbit/s airtime model. Reapply the chosen
   airtime model after `om_mesh_reset()`, which restores that default.
4. Serialize all operations on a session. Independent sessions have no
   shared mutable state. A radio interrupt handler and an audio task must
   not mutate the same session concurrently.
5. Supply a monotonic `uint32_t` microsecond clock through `now_us` and an
   unbiased 32-bit random value through `random_u32`. Missing callbacks
   return zero; this does not provide the timing and contention behavior
   needed by a live node.

`OM_CAP_AUDIO_ORIGINATE`, `OM_CAP_AUDIO_RELAY`, `OM_CAP_LINK_ED_RESPONSE` and
`OM_CAP_TYPE2_ADVERTISE` enable their respective features. Capability flags
do not configure the radio or start PCM capture.

### 13.2 Receive and Audio Handoff

Pass one complete PSDU, including its PHY FCS, to
`om_mesh_receive_psdu()` with the local receive timestamp and optional raw
ED metadata. The buffer starts at outer-header byte zero; the radio PHR
length byte, timestamps, RSSI/LQI and radio-status bytes are not part of it.
Configure the driver to retain the actual received PHY FCS bytes. The function does not retain the supplied radio buffer. Inspect
`OMReceiveEvent` only after a successful return:

| No. | Event | Application action |
| ---: | --- | --- |
| 1 | `OM_RECEIVE_AUDIO` | Decode the copied 96-byte payload as three consecutive 32-byte Speex frames, then apply jitter buffering, PLC, mixing and playout. |
| 2 | `OM_RECEIVE_TOPOLOGY` | Use the generation value and `om_mesh_copy_topology()` to obtain a topology snapshot. |
| 3 | `OM_RECEIVE_CONTROL` | Handle the copied canonical control header/body according to the application's product behavior. |
| 4 | `OM_RECEIVE_NONE` | No application payload is produced; an unknown topology origin at the 64-record limit can be accepted but ignored. |

`om_mesh_copy_topology()` returns retained records in stable slot order and
can report their generation. `om_mesh_copy_topology_ids()` returns the total
count of valid topology IDs and copies the smallest IDs in ascending order
up to the caller’s capacity. `om_mesh_strongest_direct_node()` selects the
strongest directly heard node with valid RSSI, breaking ties by smaller ID;
a topology advertisement is not required for that selection. Build consumers
against the public header that accompanies the linked library.

For locally originated audio, accumulate three complete 32-byte encoded
frames and pass the 96-byte payload to `om_mesh_submit_audio()` with its
origin timestamp. Do not pass a PCM block or a single encoded 20-ms frame to
this API. The function copies the payload into the queue. Handle queue-full
and capability errors explicitly; the library does not encode audio or
invent missing frames.

Submit application-controlled requests or responses through
`om_mesh_submit_control()` with `OMControlTx`. Its type determines canonical
body length and target form. The library copies the target/body and checks
the request; the application chooses product triggers and response policy.
The host command IDs of a particular device are not an additional radio
protocol to implement.

### 13.3 Transmit and Radio Completion

1. Poll `om_mesh_take_tx()` for ready work. A false result can mean no ready
   record, not just an empty queue. The call removes and copies one queued
   record and updates its transmit age using the clock callback.
2. Call `om_mesh_encode_tx()` to produce a complete PSDU with outer CRC and
   PHY FCS. Provide room for up to 127 bytes and use the returned length.
3. Submit that PSDU through the radio adapter promptly. Set the radio
   PHR to the returned PSDU length; PHR is not an extra byte in the library
   output buffer. Do not append either
   trailer again. If hardware generates PHY FCS, configure its frame-buffer
   contract and PHR length so the supplied final two bytes are not treated as
   additional payload. The audio PHR length remains 122.
4. Report the adapter result through `om_mesh_report_tx()` as
   `OM_TX_ACCEPTED`, `OM_TX_BUSY` or `OM_TX_ERROR`. Accepted means the radio
   accepted the transmission; it is not an acknowledgment by another node.

`om_mesh_report_tx()` updates topology-transmit statistics only. It does not
requeue failed work or implement acknowledgments. The adapter/application
owns busy/error recovery. Keep the interval between taking a record and
transmitting it short: encoding does not refresh its previously calculated
transmit-age field.

### 13.4 Maintenance and Scheduling

Choose one advertisement scheduling mode:

| No. | Mode | Required calls |
| ---: | --- | --- |
| 1 | PCM cadence | Call `om_mesh_tick_20ms()` once per 20-ms step. It advances receive-side lifetime state and the PCM-driven advertisement countdown when advertising is enabled. |
| 2 | Deadline scheduling | Call `om_mesh_advert_start()` once, use `om_mesh_next_deadline()` and call `om_mesh_advance()` at the preparation/send deadlines. Separately call `om_mesh_receive_tick()` at the 20-ms maintenance cadence. |

Do not run both advertisement schedulers for the same session. Do not add a
second receive tick to `om_mesh_tick_20ms()`, which already advances that
state. Receive-only operation can use `om_mesh_receive_tick()` without
originating advertisements.

The deadline API describes Type-2 advertisement deadlines, not all relay
queue deadlines. Service `om_mesh_take_tx()` regularly enough for the
millisecond contention buckets. Calling `om_mesh_advance()` does not replace
radio queue service, audio processing or receive maintenance.

### 13.5 Channel Scan

`om_mesh3_scan_primary_schedule()` returns six windows in selector order:
1 through 6, each 2,500 ms at 1 Mbit/s. Apply each window's rate and PHY
channel to the radio. Pass complete PSDUs to `om_mesh3_scan_ingest()` with
the one-based selector, the radio-CRC result and raw ED value.

After all six primary selectors complete, `om_mesh3_scan_should_run_fallback()`
is true only if no valid record was accumulated. The optional fallback rate
is 2 Mbit/s; the application owns that radio scan. Do not treat it as profile
negotiation or enable it merely because one channel is quiet.

`om_mesh3_scan_best()` selects strongest median RSSI, then valid-frame count,
then selector. A scan helper does not retune the radio, start a session or
change the session airtime model.

## 14. Integration Limits

| No. | Area | Implementer responsibility or boundary |
| ---: | --- | --- |
| 1 | Identity and keys | Provision a stable, unique identity and the correct 16-byte key; this profile supplies no discovery, rotation or persistence service. |
| 2 | Radio | Supply a chip-specific driver, complete PSDU/FCS handling, timestamps and CCA/retry behavior consistent with the timing contract. |
| 3 | Audio | Supply Speex, jitter/PLC, mixing and PCM playout; six peer records do not provide an audio output device. |
| 4 | Timing | Service microsecond timestamps, millisecond contention and 20-ms maintenance without duplicate ticks or arbitrary buffering. |
| 5 | Capacity | Bound every queue/table. The 19-ID wire limit, 64 local observations and six audio peers have different roles and are not a total network-participant limit. |
| 6 | Diagnostics | Device-address and energy-detection exchanges are optional product features, not mesh startup requirements. |
| 7 | Profiles | OpenMesh 2.0 sessions, automatic profile negotiation and Private Group Mesh coordination are outside the implementation scope. |
| 8 | Product integration | Matching the wire profile does not certify every Sena™ product/firmware combination or a complete six-speaker audio pipeline. |

[Interoperability results](evidence.md) list the measured operating conditions
and remaining device-level validation limits. They supplement the build
contract above; they do not add a startup or on-air handshake requirement.

## 15. Public References

- [Microchip AT86RF231 datasheet](https://ww1.microchip.com/downloads/aemDocuments/documents/OTH/ProductDocuments/DataSheets/doc8111.pdf)
- [Analog Devices ADSP-BF706](https://www.analog.com/en/products/adsp-bf706.html)
- [Analog Devices BF70x Hardware Reference](https://www.analog.com/media/en/dsp-documentation/processor-manuals/BF70x_BlackfinProcessorHardwareReference.pdf)
- [Skyworks RFX2401C datasheet](https://www.skyworksinc.com/-/media/SkyWorks/Documents/Products/2301-2400/RFX2401C_204359C.pdf)
- [Qualcomm CSR8675](https://www.qualcomm.com/audio/products/csr8675)
- [Xiph Speex source](https://github.com/xiph/speex)
- [Xiph SpeexDSP jitter-buffer source](https://github.com/xiph/speexdsp/blob/master/libspeexdsp/jitter.c)
- [Sena™ 30K FCC internal photographs](https://fccid.io/S7A-SP46/Internal-Photos/Internal-Photos-3573927)
- [Sena™ 30K FCC mesh test report](https://fccid.io/S7A-SP46/Test-Report/Test-Report-1-ZigBee-3574016)
- [Sena™ 60S FCC mesh test report](https://fccid.io/S7A-SP165/Test-Report/Test-Report-MESH-7602990)
- [Sena™ 30K support: OpenMesh 2.0 Open Mesh channels 1 through 9 and default channel 1](https://community.sena.com/hc/en-us/articles/115004735623-Using-the-Mesh-in-Open-Mesh)
- [Sena™ OpenMesh Protocol Version 3.0 user guide: six Open Mesh channels, default channel 1 and ordered channel selection](https://firmware.sena.com/senabluetoothmanager/UserGuide_SURGE_1.1.0_en_250408.pdf)
- [Sena™ 30K product page: OpenMesh Protocol Version 3.0 Open Mesh has six channels](https://www.sena.com/en-us/product/30k/)
- [Sena™ 30K user guide: Open Mesh, Group Mesh and simultaneous-talker limits](https://firmware.sena.com/senabluetoothmanager/UsersGuide_app_30K_4.0.0_en_220414.pdf)
