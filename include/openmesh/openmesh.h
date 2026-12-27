/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 libOpenMesh contributors. */
#ifndef OPENMESH_OPENMESH_H
#define OPENMESH_OPENMESH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Wire values and stateless codec API. */
#define MESH2_AUDIO_RESERVED_HIGH_MASK UINT32_C(0xf8000000)

/*
 * OpenMesh wire declarations.
 *
 * The identifiers describe the packet types used by the compatibility profile.
 */
typedef enum MeshPacketType {
    MESH_PACKET_AUDIO_ORIGIN            = 0x00,
    MESH_PACKET_AUDIO_RELAY             = 0x01,
    MESH_PACKET_TOPOLOGY_ADVERTISEMENT  = 0x02,
    /* Mesh-2 compatibility value; OpenMesh Protocol Version 3.0 filters this value. */
    MESH_PACKET_TYPE0_HOP_ACK           = 0x03,
    MESH_PACKET_GROUP_ID_ADVERTISEMENT  = 0x05,
    MESH_PACKET_GROUP_ID_RESPONSE       = 0x06,
    MESH_PACKET_DEVICE_ADDRESS_REQUEST  = 0x07,
    MESH_PACKET_DEVICE_ADDRESS_RESPONSE = 0x08,
    MESH_PACKET_LINK_ED_REQUEST         = 0x09,
    MESH_PACKET_LINK_ED_RESPONSE        = 0x0a,
} MeshPacketType;

enum {
    MESH2_OUTER_HEADER_SIZE = 20,
    MESH2_FORMAT_VERSION_SHIFT = 5,
    MESH2_FORMAT_VERSION_MASK = 0xe0,
    MESH2_FORMAT_VERSION_VALUE = 1,
    MESH2_FORMAT_VERSION_ENCODED =
        MESH2_FORMAT_VERSION_VALUE << MESH2_FORMAT_VERSION_SHIFT,
    MESH2_GROUP_ID_MASK = 0x3fff,
    /* Normal Open Mesh uses this fixed field value; this is not a channel. */
    MESH_OPEN_MESH_SCOPE_ID = 0x0000,
    MESH2_HOP_SHIFT = 4,
    MESH2_HOP_MASK = 0xf0,
    MESH2_TYPE_MASK = 0x0f,
    MESH2_AUDIO_RECORD_INDEX_MASK = 0x00ffffff,
    MESH2_AUDIO_CODEC_FRAME_COUNT_SHIFT = 24,
    MESH2_AUDIO_CODEC_FRAME_COUNT_MASK = 0x07,
    MESH2_AUDIO_CODEC_FRAMES_PER_RECORD = 2,
    MESH2_AUDIO_SPEEX_QUALITY = 5,
    MESH2_AUDIO_SPEEX_LOW_SUBMODE = 5,
    MESH2_AUDIO_SPEEX_HIGH_SUBMODE = 1,
    MESH2_AUDIO_SPEEX_BITS_PER_FRAME = 336,
    MESH2_AUDIO_ENCODED_BYTES_PER_FRAME =
        MESH2_AUDIO_SPEEX_BITS_PER_FRAME / 8,
    MESH2_AUDIO_BODY_HEADER_SIZE = 4,
    MESH2_AUDIO_FRAME_SIZE =
        MESH2_OUTER_HEADER_SIZE + MESH2_AUDIO_BODY_HEADER_SIZE +
        MESH2_AUDIO_CODEC_FRAMES_PER_RECORD * MESH2_AUDIO_ENCODED_BYTES_PER_FRAME,
    /* RF231 PHY FCS, not the two-byte Sena™ CRC in MESH3_CRC_SIZE. */
    MESH_PHY_FCS_SIZE = 2,
    MESH2_AUDIO_PHR_LENGTH = MESH2_AUDIO_FRAME_SIZE + MESH_PHY_FCS_SIZE,
    MESH2_AUDIO_POSITION_MODULUS = 0x7fffffff,
    MESH3_OUTER_HEADER_SIZE = 17,
    MESH3_FORMAT_FAMILY_SHIFT = 4,
    MESH3_FORMAT_FAMILY_MASK = 0xf0,
    MESH3_FORMAT_FAMILY_VALUE = 1,
    MESH3_FORMAT_FAMILY_ENCODED =
        MESH3_FORMAT_FAMILY_VALUE << MESH3_FORMAT_FAMILY_SHIFT,
    MESH3_GROUP_ID_MASK = 0x3fff,
    MESH3_HOP_SHIFT = 5,
    MESH3_HOP_MASK = 0xe0,
    MESH3_TYPE_MASK = 0x1f,
    MESH3_AUDIO_CODEC_FRAME_COUNT_MASK = 0x07,
    MESH3_AUDIO_CODEC_FRAMES_PER_RECORD = 3,
    MESH3_AUDIO_SPEEX_QUALITY = 4,
    MESH3_AUDIO_SPEEX_LOW_SUBMODE = 4,
    MESH3_AUDIO_SPEEX_HIGH_SUBMODE = 1,
    MESH3_AUDIO_SPEEX_BITS_PER_FRAME = 256,
    MESH3_AUDIO_ENCODED_BYTES_PER_FRAME =
        MESH3_AUDIO_SPEEX_BITS_PER_FRAME / 8,
    /* Header byte 12: bit 0 completes target ID, bits 7:1 encode body length. */
    MESH3_BODY_LENGTH_BYTE_OFFSET = 12,
    MESH3_BODY_LENGTH_SHIFT = 1,
    MESH3_BODY_LENGTH_MASK = 0xfe,
    MESH3_BODY_LENGTH_VALUE_MASK = 0x7f,
    MESH3_TARGET_ID_TAIL_MASK = 0x01,
    MESH3_RECORD_COUNTER_MASK = 0x007fffff,
    MESH3_RECORD_PROTECTED_FLAG = 0x00800000,
    MESH3_OUTER_BROADCAST_FLAG = 0x08,
    MESH3_RECORD_PREFIX_SIZE = 3,
    MESH3_PAYLOAD_SIZE =
        MESH3_AUDIO_CODEC_FRAMES_PER_RECORD *
        MESH3_AUDIO_ENCODED_BYTES_PER_FRAME,
    MESH3_AUDIO_ENCODED_RING_PAYLOADS = 2,
    MESH3_AUDIO_ENCODED_RING_SIZE =
        MESH3_AUDIO_ENCODED_RING_PAYLOADS * MESH3_PAYLOAD_SIZE,
    MESH3_CRC_SIZE = 2, /* Sena™ CRC-16/XMODEM; not MESH_PHY_FCS_SIZE */
    MESH3_OUTER_CRC_SIZE = 2, /* XMODEM over the transmitted header and body. */
    /* Only payload and CRC are transformed; the three-byte prefix stays clear. */
    MESH3_PROTECTED_DATA_SIZE = MESH3_PAYLOAD_SIZE + MESH3_CRC_SIZE,
    MESH3_PROTECTED_BODY_SIZE =
        MESH3_RECORD_PREFIX_SIZE + MESH3_PROTECTED_DATA_SIZE,
    MESH3_PROTECTED_FRAME_SIZE =
        MESH3_OUTER_HEADER_SIZE + MESH3_PROTECTED_BODY_SIZE,
    MESH3_AUDIO_PHR_LENGTH = MESH3_PROTECTED_FRAME_SIZE + MESH3_OUTER_CRC_SIZE + MESH_PHY_FCS_SIZE,
    MESH3_AES_INPUT_SIZE = 16,
    MESH3_AUDIO_RELAY_HOP_LIMIT = 4,
    MESH_AUDIO_SAMPLE_RATE_HZ = 16000,
    MESH_AUDIO_CODEC_FRAME_SAMPLES = 320,
    MESH_AUDIO_CODEC_FRAME_MS =
        (1000 * MESH_AUDIO_CODEC_FRAME_SAMPLES) / MESH_AUDIO_SAMPLE_RATE_HZ,
    MESH3_AUDIO_RECORD_MS =
        MESH3_AUDIO_CODEC_FRAMES_PER_RECORD * MESH_AUDIO_CODEC_FRAME_MS,
    /* The maintenance tick follows one 320-sample PCM handoff. */
    MESH3_MAINTENANCE_TICK_US = MESH_AUDIO_CODEC_FRAME_MS * 1000,
    MESH3_ADVERT_PERIOD_TICKS = 60,
    MESH3_ADVERT_PHASE_US =
        MESH3_ADVERT_PERIOD_TICKS * MESH3_MAINTENANCE_TICK_US,
    MESH3_ADVERT_NOMINAL_LEAD_US = 60000,
    MESH3_ADVERT_SLOT_SPACING_US = MESH3_MAINTENANCE_TICK_US,
    MESH3_ADVERT_MAX_SLOT_OFFSET = 3,
    MESH3_TOPOLOGY_CLUSTER_GUARD_US = 250,
    MESH3_TOPOLOGY_CLEARANCE_GUARD_US = 4750,
    MESH3_PEER_IDLE_TICKS = 50,
    MESH3_AUDIO_JITTER_MARGIN_SAMPLES = 1280,
    MESH3_AUDIO_JITTER_RESYNC_MISSED_GETS = 20,
    MESH3_RELAY_QUALITY_WINDOW = 16,
    MESH3_RELAY_FALLBACK_BUDGET = 50,
    MESH3_RELAY_HOP1_DELAY_BUCKET_US = 1000,
    MESH3_RELAY_HOP1_FAMILY_0_MIN_US = 2000,
    MESH3_RELAY_HOP1_FAMILY_0_MAX_US = 6000,
    MESH3_RELAY_HOP1_FAMILY_1_MIN_US = 3500,
    MESH3_RELAY_HOP1_FAMILY_1_MAX_US = 7500,
    MESH_AUDIO_SPEEX_BITSTREAM_VERSION = 4,
    MESH_AUDIO_SPEEX_VBR_ENABLED = 0,
    MESH_AUDIO_SPEEX_VAD_ENABLED = 0,
    MESH_AUDIO_SPEEX_DTX_ENABLED = 0,
    MESH_AUDIO_SPEEX_HIGHPASS_ENABLED = 1,
    MESH_AUDIO_PEER_RECORDS = 6,
    MESH_AUDIO_MIXER_SLOTS = 6,
    MESH_AUDIO_PLAYBACK_CHANNELS = 2,
    MESH_AUDIO_PLAYBACK_BLOCK_BYTES =
        MESH_AUDIO_CODEC_FRAME_SAMPLES * MESH_AUDIO_PLAYBACK_CHANNELS * 2,
    MESH3_TOPOLOGY_MAX_IDS = 19,
    MESH3_RELAY_TOPOLOGY_ID_COUNT = MESH3_TOPOLOGY_MAX_IDS,
    MESH3_TOPOLOGY_MAX_RECORDS = 19,
    MESH3_TOPOLOGY_BODY_PREFIX_SIZE = 3,
    MESH3_TOPOLOGY_BODY_MAX_SIZE = 60,
    MESH3_TOPOLOGY_RECORD_SIZE = 124,
    MESH3_TOPOLOGY_LIFETIME_TICKS = 1500,
    MESH3_TOPOLOGY_LIFETIME_US =
        MESH3_TOPOLOGY_LIFETIME_TICKS * MESH3_MAINTENANCE_TICK_US,
    MESH3_TOPOLOGY_STALE_US = 60000000,
    MESH3_TOPOLOGY_EMIT_MIN_LIFETIME = 1376,
    MESH3_TOPOLOGY_EMIT_MIN_RECEIVE_BITS = 23,
    MESH3_WILDCARD_GROUP_ID = 0x3fff,
    MESH3_NODE_ID_LOW24_MASK = 0x00ffffff,
    MESH3_NODE_ID_FAMILY_BIT = 0x01000000,
    MESH3_NODE_ID_FAMILY_0_MSB = 0x95,
    MESH3_NODE_ID_FAMILY_1_MSB = 0xce,
    MESH3_BROADCAST_COMPRESSED_NODE_ID = 0x03ffffff,
    MESH3_AES_BROADCAST_TARGET = 0x3fffffff,
    MESH3_AES_DOMAIN_CONSTANT = 0xc7,
    /* Canonical clear-control body sizes for the compatibility profile. */
    MESH_GROUP_ID_CONTROL_BODY_SIZE = 2,
    MESH_DEVICE_ADDRESS_BODY_SIZE = 6,
    MESH_LINK_ED_BODY_SIZE = 1
};

/** Compress a full 32-bit node ID into the 25-bit OpenMesh Protocol Version 3.0 representation. The
 * family byte selects bit 24; this helper does not translate the AES broadcast
 * sentinel to the on-air broadcast node ID. */
static inline uint32_t mesh3_node_id_compress(uint32_t full_node_id)
{
    uint32_t family = full_node_id >> 24;
    uint32_t compressed = full_node_id & MESH3_NODE_ID_LOW24_MASK;

    if (family != MESH3_NODE_ID_FAMILY_0_MSB)
        compressed |= MESH3_NODE_ID_FAMILY_BIT;
    return compressed;
}

/** Expand a compressed 25-bit OpenMesh Protocol Version 3.0 node ID to its canonical 32-bit form.
 * Bit 24 selects the canonical family byte. */
static inline uint32_t mesh3_node_id_expand(uint32_t compressed_node_id)
{
    uint32_t family = (compressed_node_id & MESH3_NODE_ID_FAMILY_BIT)
        ? MESH3_NODE_ID_FAMILY_1_MSB
        : MESH3_NODE_ID_FAMILY_0_MSB;

    return (family << 24) |
        (compressed_node_id & MESH3_NODE_ID_LOW24_MASK);
}

/** Expand a modulo-2^23 record counter into its signed audio sample position.
 * frame_count is the number of codec frames carried by the record. */
static inline uint32_t mesh3_audio_position(uint32_t counter23, uint8_t frame_count)
{
    uint32_t signed_counter = counter23 & MESH3_RECORD_COUNTER_MASK;

    if (signed_counter & 0x00400000u)
        signed_counter |= 0xff800000u;
    return signed_counter * (uint32_t)frame_count *
        (uint32_t)MESH_AUDIO_CODEC_FRAME_SAMPLES;
}

/** Return nonzero when incoming is at least one codec frame later than last,
 * using the protocol's half-range wraparound comparison. */
static inline int mesh3_audio_position_is_forward(uint32_t incoming, uint32_t last)
{
    return ((incoming - (last + (uint32_t)MESH_AUDIO_CODEC_FRAME_SAMPLES)) &
        0x80000000u) == 0;
}

/*
 * Mesh-2 outer header for comparison with the PlusMesh v2.4 profile.
 * The two fields at offsets 16 and 17 remain semantically unresolved.
 * group_id_le14 uses only 14 bits. In normal Open Mesh it is fixed to zero;
 * a nonzero value belongs to the separate private Group-Mesh path. Node IDs
 * are stored as 32-bit values.
 */
typedef struct Mesh2OuterHeader {
    uint8_t format_and_flags;          /* upper 3 bits format version */
    uint8_t group_id_le14[2];          /* fixed MESH_OPEN_MESH_SCOPE_ID in Open Mesh */
    uint8_t origin_node_id_le[4];
    uint8_t previous_hop_node_id_le[4];
    uint8_t target_node_id_le[4];
    uint8_t sequence;
    uint8_t unknown_header_fields[2];
    uint8_t hop_and_type;              /* upper 4 bits hop; lower 4 bits type */
    uint8_t body_control;              /* type-dependent length or control */
} Mesh2OuterHeader;

/*
 * First four bytes of a Mesh-2 audio body. In little-endian bit numbering,
 * bits 0..23 are the record index and bits 24..26 are the codec-frame count.
 * The firmware sender clears reserved bits 27..31 and the receiver ignores
 * them. Compatible serializers must emit zero. Use the MESH2_AUDIO_* masks
 * above rather than implementation-defined C bit-fields.
 */
typedef struct Mesh2AudioBodyHeader {
    uint8_t record_index_and_frame_count_le[4];
} Mesh2AudioBodyHeader;

/*
 * OpenMesh Protocol Version 3.0 audio payload: three independently reset, byte-aligned raw Speex
 * Wideband bitstreams. There is no per-frame length and no additional audio
 * header inside these 96 bytes.
 */
typedef struct Mesh3AudioPayload {
    uint8_t speex_wideband_frame[MESH3_AUDIO_CODEC_FRAMES_PER_RECORD]
                                        [MESH3_AUDIO_ENCODED_BYTES_PER_FRAME];
} Mesh3AudioPayload;

/*
 * OpenMesh Protocol Version 3.0 wire declarations for the
 * PlusMesh-v2.5/30K-v3.5 compatibility profile.
 *
 * packed_group_and_node_ids contains, in order:
 *   - 14-bit scope/group ID: byte 1 and low six bits of byte 2; fixed to
 *     MESH_OPEN_MESH_SCOPE_ID in normal Open Mesh;
 *   - 25-bit origin ID: bits 6..30 of the word beginning at byte 2;
 *   - 25-bit previous-hop ID: bits 7..31 of the word beginning at byte 5;
 *   - 25-bit target ID: bytes 9..11 plus bit 0 of byte 12.
 * The remaining seven bits of byte 12 encode body length. Byte 14 is the
 * modulo-256 transmit sequence and is part of the OpenMesh Protocol Version 3.0 AES input.
 *
 * These byte-only structures have alignment one and require no compiler-
 * specific packing attribute.
 */
typedef struct Mesh3CompressedOuterHeader {
    uint8_t flags;                    /* upper 4 bits family 1; bits 0..2 audio count; bit 3 broadcast */
    uint8_t packed_group_origin_previous_and_target_low24[11];
    uint8_t target_tail_and_body_length; /* target is selected from reverse topology or broadcast */
    uint8_t hop_and_type;             /* upper 3 bits hop; lower 5 bits type */
    uint8_t sequence;                 /* new for local TX; preserved by audio relay */
    uint8_t transmit_age_10ticks_le[2]; /* elapsed timer ticks / 10; zero if unused */
} Mesh3CompressedOuterHeader;

/** Complete protected OpenMesh Protocol Version 3.0 audio record before its outer CRC and PHY FCS.
 * The prefix remains clear; payload and inner CRC are AES-protected. */
typedef struct Mesh3ProtectedFrame {
    Mesh3CompressedOuterHeader outer_header;
    uint8_t counter23_and_protection_flag[3]; /* little-endian 24-bit prefix */
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    uint8_t crc16_xmodem_le[MESH3_CRC_SIZE];
} Mesh3ProtectedFrame;

/* Derived input encrypted once to obtain the repeated 16-byte keystream. */
typedef struct Mesh3AesInputBlock {
    uint8_t origin_node_id_le[4];
    uint8_t group_id_le14[2];          /* fixed MESH_OPEN_MESH_SCOPE_ID in Open Mesh */
    uint8_t record_counter23_be[3];
    uint8_t sequence;                  /* copied from outer-header byte 14 */
    uint8_t domain_constant_c7;        /* MESH3_AES_DOMAIN_CONSTANT */
    uint8_t hop_and_type;
    uint8_t target_node_id_be[4];      /* expanded ID, or MESH3_AES_BROADCAST_TARGET */
} Mesh3AesInputBlock;

/*
 * Maximum type-0x02 body. A locally generated body is either empty or has
 * length 3 + 3*N for 1 <= N <= 19. Bitmap bit N supplies compressed node-ID
 * bit 24 for node_id_low24_le[N].
 */
typedef struct Mesh3TopologyAdvertisementBodyMax {
    uint8_t id_family_bitmap_le24[MESH3_TOPOLOGY_BODY_PREFIX_SIZE];
    uint8_t node_id_low24_le[MESH3_TOPOLOGY_MAX_IDS][3];
} Mesh3TopologyAdvertisementBodyMax;

/** Two-byte little-endian body used by clear group-ID controls. */
typedef struct MeshGroupIdControlBody {
    uint8_t group_id_le[MESH_GROUP_ID_CONTROL_BODY_SIZE];
} MeshGroupIdControlBody;

/** Six-byte device-address payload used by a clear device-address response. */
typedef struct MeshDeviceAddressResponseBody {
    uint8_t device_address[MESH_DEVICE_ADDRESS_BODY_SIZE];
} MeshDeviceAddressResponseBody;

/** One-byte PHY energy-detection payload used by a clear Link-ED response. */
typedef struct MeshLinkEdResponseBody {
    uint8_t phy_ed_level;
} MeshLinkEdResponseBody;

/*
 * OpenMesh Protocol Version 3.0 audio acceptance rule:
 *   type is AUDIO_ORIGIN or AUDIO_RELAY;
 *   body length extracted from target_tail_and_body_length bits 7:1 is 101;
 *   protection flag bit 23 is set before unprotection;
 *   a known origin passes mesh3_audio_position_is_forward().
 * A previously unseen origin passes the position gate. The comparison is
 * performed before unprotection and CRC validation. Known-origin wrap uses
 * mesh3_audio_position() and mesh3_audio_position_is_forward(): the sender
 * increments modulo 2^23; the receiver sign-extends the 23-bit counter
 * (protection flag excluded) and accepts a half-range forward step, including
 * 0x7fffff -> 0.
 * A relay accepts input hop values 0..3, increments hop, forces AUDIO_RELAY,
 * replaces previous hop, preserves origin/target/sequence/counter and
 * re-protects.
 * OpenMesh Protocol Version 3.0 control types 0x02 and 0x05..0x0a use the clear outer-header path.
 * Only types 0x05/0x06 force the wildcard group ID 0x3fff.
 * A compatible implementation must require the canonical clear-control body
 * sizes above and reject a declared body that exceeds the received frame.
 */

/** Portable OpenMesh Protocol Version 3.0 codec. It uses no heap, operating-system, or radio API. */
enum {
    OM_MESH3_OK = 0,
    OM_MESH3_ERR_ARG = -1,
    OM_MESH3_ERR_FORMAT = -2,
    OM_MESH3_ERR_LENGTH = -3,
    OM_MESH3_ERR_SCOPE = -4,
    OM_MESH3_ERR_TYPE = -5,
    OM_MESH3_ERR_PROTECT = -6,
    OM_MESH3_ERR_CRC = -7,
    OM_MESH3_ERR_POSITION = -8,
    OM_MESH3_ERR_SELF = -9,
    OM_MESH3_ERR_FULL = -10
};

/** Sentinel local node ID for tools that validate frames without self-frame
 * rejection, such as the scan collector. */
#define OM_MESH3_NO_LOCAL_ID UINT32_C(0xffffffff)

/** Protocol selected by the current portable session API. */
enum OMProtocol {
    OM_PROTOCOL_MESH3 = 3
};

/** Public bounds and fixed scan parameters. Scan dwell times are milliseconds;
 * storage constants include alignment headroom for their opaque objects. */
enum {
    OM_MESH3_MAX_PSDU_BYTES = 127,
    OM_MESH3_SELECTOR_COUNT = 6,
    OM_MESH3_SCAN_SELECTOR_COUNT = OM_MESH3_SELECTOR_COUNT,
    OM_MESH3_SCAN_DWELL_MS = 2500,
    OM_MESH3_SCAN_RATE_PRIMARY_MBPS = 1,
    OM_MESH3_SCAN_RATE_FALLBACK_MBPS = 2,
    OM_MESH3_SCAN_RSSI_CAPACITY = 8,
    OM_MESH3_SCAN_STORAGE_BYTES = 256,
    OM_MESH3_KEY_STORAGE_BYTES = 256,
    OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES = MESH_DEVICE_ADDRESS_BODY_SIZE
};

/** Decoded OpenMesh Protocol Version 3.0 outer-header fields. Node IDs are compressed 25-bit values;
 * group_id uses 14 bits; transmit_age_10us counts ten-microsecond units.
 * om_header_decode() and om_header_encode() convert between this value and the
 * 17-byte on-air representation. */
typedef struct OMMesh3Header {
    uint8_t flags;
    uint16_t group_id;
    uint32_t origin25;
    uint32_t previous_hop25;
    uint32_t target25;
    uint8_t body_length;
    uint8_t hop;
    uint8_t type;
    uint8_t sequence;
    uint16_t transmit_age_10us;
} OMMesh3Header;

/** Opaque expanded AES-128 key used by the low-level audio codec. */
typedef struct OMMesh3Key OMMesh3Key;

/** Caller-owned, aligned storage for an OMMesh3Key. Its representation is
 * private; initialize it once and retain the returned key pointer for
 * om_protect_audio() and om_unprotect_audio(). */
typedef union OMMesh3KeyStorage {
    max_align_t alignment;
    uint8_t bytes[OM_MESH3_KEY_STORAGE_BYTES];
} OMMesh3KeyStorage;

/** Context for stateless OpenMesh Protocol Version 3.0 frame admission. local25 enables self-frame
 * rejection unless it is OM_MESH3_NO_LOCAL_ID. Audio with local origin25 or
 * previous_hop25 is rejected in every accepted scope, before decryption and
 * audio-position checks. IDs compare all 25 bits. known_origin and
 * last_position enable the forward-only audio-position gate. */
typedef struct OMMesh3Admit {
    uint32_t local25;
    int known_origin;
    uint32_t last_position;
    uint8_t replay_admit;
} OMMesh3Admit;

/** Opaque primary/fallback scan accumulator. Calls using one instance must be
 * serialized by its owner. */
typedef struct OMMesh3Scan OMMesh3Scan;

/** Caller-owned, aligned storage for one OMMesh3Scan. It is initialized by
 * om_mesh3_scan_init() and must outlive the returned scan pointer. */
typedef union OMMesh3ScanStorage {
    max_align_t alignment;
    uint8_t bytes[OM_MESH3_SCAN_STORAGE_BYTES];
} OMMesh3ScanStorage;

/** One primary scan dwell window. selector is one-based; phy_channel is its
 * resolved IEEE 802.15.4 channel; rate_mbps is the attempted PHY data rate. */
typedef struct OMMesh3ScanWindow {
    uint8_t selector;
    uint8_t phy_channel;
    uint16_t dwell_ms;
    uint8_t rate_mbps;
} OMMesh3ScanWindow;

/** Required API arguments are checked with standard C assertions when
 * parameter assertions are enabled. Production builds define NDEBUG, so these
 * checks add no code. In assertion-enabled builds, a contract violation
 * terminates before its documented fallback status return. */

/** Decode exactly MESH3_OUTER_HEADER_SIZE on-air header bytes into out. The
 * function checks arguments but does not validate a complete frame. */
int om_header_decode(const uint8_t raw[MESH3_OUTER_HEADER_SIZE], OMMesh3Header *out);

/** Encode an OMMesh3Header into exactly MESH3_OUTER_HEADER_SIZE on-air bytes.
 * Values are truncated to their defined field widths; callers validate record
 * semantics separately with om_rx_admit(). */
int om_header_encode(const OMMesh3Header *in, uint8_t raw[MESH3_OUTER_HEADER_SIZE]);

/** Return the CRC-16/XMODEM of data[0..len). data must be non-NULL when len is
 * nonzero. */
uint16_t om_crc16_xmodem(const uint8_t *data, size_t len);

/** Return the IEEE 802.15.4 reflected PHY FCS of data[0..len). data must be
 * non-NULL when len is nonzero. */
uint16_t om_phy_fcs(const uint8_t *data, size_t len);

/** Validate a complete OpenMesh Protocol Version 3.0 PSDU, including the outer CRC and PHY FCS, and
 * return its header-plus-body record length in record_len. */
int om_psdu_unwrap(const uint8_t *frame, size_t psdu_len, size_t *record_len);

/** Convert elapsed local microseconds to the saturating ten-microsecond
 * transmit-age field used by the OpenMesh Protocol Version 3.0 header. */
uint16_t om_transmit_age(uint32_t elapsed_us);

/** Return the on-air time in microseconds for a record body of body_length at
 * the supplied microseconds-per-byte physical rate. */
uint32_t om_airtime_us(uint8_t us_per_byte, uint8_t body_length);

/** Backproject a reception timestamp by an OpenMesh Protocol Version 3.0 transmit age and airtime.
 * Unsigned arithmetic naturally handles timer wraparound. */
uint32_t om_backproject_us(uint32_t rx_us, uint16_t age_10us, uint32_t airtime_us);

/** Build the 16-byte AES input block for an audio record. raw is the encoded
 * outer header and counter23 must fit MESH3_RECORD_COUNTER_MASK. */
int om_aes_input(const uint8_t raw[MESH3_OUTER_HEADER_SIZE], uint32_t counter23,
                 uint8_t out[MESH3_AES_INPUT_SIZE]);

/** Expand a 16-byte AES-128 key into caller-owned storage and return its
 * opaque handle through out. storage, key, and out must be non-NULL. */
int om_mesh3_key_init(OMMesh3KeyStorage *storage, const uint8_t key[16],
                      OMMesh3Key **out);

/** Encrypt one AES block with a non-NULL initialized OpenMesh Protocol Version 3.0 key. in and out
 * may be the same 16-byte buffer. */
void om_mesh3_key_encrypt_block(const OMMesh3Key *key,
                                const uint8_t in[MESH3_AES_INPUT_SIZE],
                                uint8_t out[MESH3_AES_INPUT_SIZE]);

/** Add CRC and AES protection to an in-place audio record of exactly
 * MESH3_PROTECTED_FRAME_SIZE bytes. */
int om_protect_audio(const OMMesh3Key *key,
                     uint8_t frame[MESH3_PROTECTED_FRAME_SIZE]);

/** Remove AES protection from an in-place audio record and verify its inner
 * CRC. On an error, the frame contents are unspecified. */
int om_unprotect_audio(const OMMesh3Key *key,
                       uint8_t frame[MESH3_PROTECTED_FRAME_SIZE]);

/** Decode and validate a header-plus-body record before decryption. cfg
 * supplies self-frame and audio-position context; hdr receives the decoded
 * header on success. frame must contain at least len bytes. */
int om_rx_admit(const uint8_t *frame, size_t len, const OMMesh3Admit *cfg,
                OMMesh3Header *hdr);

/** Parse a canonical topology body into up to MESH3_TOPOLOGY_MAX_IDS
 * compressed node IDs. An empty body is valid and produces an id_count of
 * zero. */
int om_topology_parse(const uint8_t *body, uint8_t body_len,
                      uint32_t ids[MESH3_TOPOLOGY_MAX_IDS], uint8_t *id_count);

/** Build a canonical topology body from id_count compressed node IDs. body
 * must hold MESH3_TOPOLOGY_BODY_MAX_SIZE bytes; body_len receives zero for an
 * empty list or the encoded length on success. */
int om_topology_build(const uint32_t *ids, uint8_t id_count, uint8_t *body,
                      uint8_t *body_len);

/** Initialize caller-owned scan storage and return its opaque scan handle. */
int om_mesh3_scan_init(OMMesh3ScanStorage *storage, OMMesh3Scan **out);

/** Resolve a one-based OpenMesh Protocol Version 3.0 selector (1 through 6)
 * to its IEEE 802.15.4 physical channel. Selector zero is invalid. */
int om_mesh3_selector_to_phy_channel(uint8_t selector, uint8_t *out);

/** Fill up to capacity primary scan windows in selector order and return the
 * number written. Pass NULL or zero capacity to query zero without writing. */
size_t om_mesh3_scan_primary_schedule(OMMesh3ScanWindow *out, size_t capacity);

/** Return nonzero only after every primary selector completed and no valid
 * OpenMesh Protocol Version 3.0 frame was accumulated in scan. */
int om_mesh3_scan_should_run_fallback(const OMMesh3Scan *scan,
                                      uint8_t completed_primary_selectors);

/** Validate and accumulate one radio-CRC-valid PSDU for selector. Returns
 * nonzero when the PSDU is an admitted OpenMesh Protocol Version 3.0 record; otherwise it leaves the
 * scan accumulator unchanged. ed is converted to an RSSI sample. */
int om_mesh3_scan_ingest(OMMesh3Scan *scan, uint8_t selector,
                         const uint8_t *psdu, size_t psdu_len,
                         int radio_crc_valid, uint8_t ed);

/** Select the accumulated selector with the strongest median RSSI, breaking
 * ties by valid-frame count and then selector. Returns nonzero and fills all
 * outputs when at least one selector has a valid record. */
int om_mesh3_scan_best(const OMMesh3Scan *scan, uint8_t *selector,
                       int16_t *median_rssi_dbm, uint32_t *valid_frame_count);

/* Stateful session API. */
#define OM_VERSION_MAJOR 1
#define OM_VERSION_MINOR 0

/** Fixed caller-storage sizes. A session retains up to 64 local topology
 * observations. Each individual OpenMesh Protocol Version 3.0 Type-2 body still carries at most
 * nineteen advertised node IDs. */
enum {
    OM_MESH_STORAGE_BYTES = 16384,
    OM_TOPOLOGY_MAX_NODES = 64
};

/** Status returned by the public API: zero is success and negative values are
 * protocol or argument errors. */
typedef int OMStatus;

/** Required public API arguments are checked with standard C assertions when
 * parameter assertions are enabled. Production builds define NDEBUG, so these
 * checks add no code. In assertion-enabled builds, a contract violation
 * terminates before its documented fallback status return. */

enum {
    OM_OK = OM_MESH3_OK,
    OM_ERR_ARG = OM_MESH3_ERR_ARG,
    OM_ERR_FORMAT = OM_MESH3_ERR_FORMAT,
    OM_ERR_LENGTH = OM_MESH3_ERR_LENGTH,
    OM_ERR_SCOPE = OM_MESH3_ERR_SCOPE,
    OM_ERR_TYPE = OM_MESH3_ERR_TYPE,
    OM_ERR_PROTECT = OM_MESH3_ERR_PROTECT,
    OM_ERR_CRC = OM_MESH3_ERR_CRC,
    OM_ERR_POSITION = OM_MESH3_ERR_POSITION,
    OM_ERR_SELF = OM_MESH3_ERR_SELF,
    OM_ERR_FULL = OM_MESH3_ERR_FULL,
    OM_ERR_DISABLED = -11
};

/** Opaque OpenMesh Protocol Version 3.0 session. A caller supplies its storage and serializes every
 * call that reads or changes the same session; libOpenMesh provides no locks. */
typedef struct OMMesh OMMesh;

/** Caller-owned, suitably aligned storage for one OMMesh. It must remain alive
 * and unmodified until the session is no longer used. */
typedef union OMMeshStorage {
    max_align_t alignment;
    uint8_t bytes[OM_MESH_STORAGE_BYTES];
} OMMeshStorage;

/** Optional callbacks used to timestamp and randomize locally scheduled work.
 * now_us returns a monotonically increasing local microsecond clock; random_u32
 * returns an unbiased 32-bit value. A NULL callback deterministically returns
 * zero. ctx is passed to both callbacks unchanged. */
typedef struct OMClock {
    uint32_t (*now_us)(void *ctx);
    uint32_t (*random_u32)(void *ctx);
    void *ctx;
} OMClock;

/** Features enabled for a session through OMConfig.capabilities. */
enum OMCapability {
    OM_CAP_AUDIO_ORIGINATE = 1u << 0,
    OM_CAP_AUDIO_RELAY = 1u << 1,
    OM_CAP_LINK_ED_RESPONSE = 1u << 2,
    OM_CAP_TYPE2_ADVERTISE = 1u << 3
};

/** Airtime constants for supported physical rates, in microseconds per byte. */
enum {
    OM_PHY_AIRTIME_US_PER_BYTE_2MBIT = 4,
    OM_PHY_AIRTIME_US_PER_BYTE_1MBIT = 8
};

/** Immutable session configuration consumed by om_mesh_init(). key must point
 * to exactly 16 AES-128 bytes. local_node is a 25-bit compressed OpenMesh Protocol Version 3.0 node
 * ID and capabilities is a bitwise OR of OMCapability values. */
typedef struct OMConfig {
    enum OMProtocol protocol;
    uint32_t local_node;
    uint32_t capabilities;
    OMClock clock;
    const uint8_t *key;
    size_t key_length;
} OMConfig;

/** Optional metadata associated with one received PSDU. ed is the radio's raw
 * energy-detection reading and is used only when ed_valid is true. */
typedef struct OMRxMetadata {
    uint8_t ed;
    bool ed_valid;
} OMRxMetadata;

/** Decoded audio delivered in an OM_RECEIVE_AUDIO event. payload is one
 * protected-record payload after successful unprotection: three 32-byte raw
 * Speex Wideband frames. libOpenMesh preserves this wire payload; an audio
 * adapter owns Speex decoding and PCM playout. */
typedef struct OMAudio {
    uint32_t origin_node;
    uint32_t position;
    uint32_t origin_us;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
} OMAudio;

/** A canonical received OpenMesh Protocol Version 3.0 clear-control value. header.body_length selects
 * the valid prefix of body; the event owns a copy and never retains a radio
 * buffer supplied by the caller. */
typedef struct OMControl {
    OMMesh3Header header;
    uint8_t body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES];
} OMControl;

/** A locally originated canonical clear control. type determines the exact
 * body length and valid target form. target_node and the valid body prefix are
 * copied when om_mesh_submit_control() queues the work. */
typedef struct OMControlTx {
    uint8_t type;
    uint32_t target_node;
    uint8_t body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES];
} OMControlTx;

/** The payload type populated by OMReceiveEvent. */
typedef enum OMReceiveKind {
    OM_RECEIVE_NONE = 0,
    OM_RECEIVE_AUDIO,
    OM_RECEIVE_TOPOLOGY,
    OM_RECEIVE_CONTROL
} OMReceiveKind;

/** Result of one accepted PSDU. kind selects audio, topology_generation, or
 * control; all fields are zeroed before the selected result is written. */
typedef struct OMReceiveEvent {
    OMReceiveKind kind;
    OMAudio audio;
    uint32_t topology_generation;
    OMControl control;
} OMReceiveEvent;

/** A queued outbound record returned by om_mesh_take_tx(). The caller owns
 * this value, may encode it with om_mesh_encode_tx(), then reports its radio
 * outcome. Only fields applicable to kind carry protocol data: payload for
 * audio, ids for Type-2 topology, and control_body for clear controls. */
typedef struct OMTx {
    uint8_t kind;
    OMMesh3Header header;
    uint32_t counter23;
    uint8_t payload[MESH3_PAYLOAD_SIZE];
    uint32_t ids[MESH3_TOPOLOGY_MAX_IDS];
    uint8_t id_count;
    union {
        uint8_t control_body[OM_MESH3_CLEAR_CONTROL_BODY_MAX_BYTES];
        /* Compatibility view of a type-0x0a body's first byte. */
        uint8_t ed;
    };
    uint32_t origin_us;
} OMTx;

/** Result reported by the radio adapter after an outbound transmission. */
typedef enum OMTxOutcome {
    OM_TX_ACCEPTED,
    OM_TX_BUSY,
    OM_TX_ERROR
} OMTxOutcome;

/** Snapshot of one retained OpenMesh Protocol Version 3.0 topology-origin record returned by
 * om_mesh_copy_topology(). All timestamps are local microseconds; an invalid
 * RSSI has rssi_valid false. neighbors contains neighbor_count compressed
 * 25-bit node IDs advertised by this origin. */
typedef struct OMTopologyNode {
    uint32_t node_id;
    uint32_t direct_seen_us;
    uint32_t indirect_seen_us;
    uint32_t topology_seen_us;
    uint32_t neighbors[MESH3_TOPOLOGY_MAX_IDS];
    uint32_t reception_history;
    uint32_t origin_us;
    uint32_t direct_origin_us;
    uint16_t lifetime_ticks;
    int8_t rssi_dbm;
    bool topology_valid;
    bool rssi_valid;
    uint8_t neighbor_count;
    bool phase_valid;
} OMTopologyNode;

/** Cumulative session counters and the most recently accepted topology
 * advertisement. Counters reset when the session is reset. */
typedef struct OMMeshStats {
    uint32_t topology_generation;
    uint8_t topology_node_count;
    uint8_t topology_advertisement_count;
    uint32_t topology_adverts_queued;
    uint32_t topology_adverts_polled;
    uint32_t topology_adverts_tx_ok;
    uint32_t topology_adverts_tx_busy;
    uint32_t topology_adverts_tx_error;
    uint8_t last_topology_advertisement_count;
    uint32_t last_topology_advertisement_ids[MESH3_TOPOLOGY_MAX_IDS];
} OMMeshStats;

/** Return the immutable libOpenMesh major.minor version string. */
const char *om_version(void);

/** Initialize an OpenMesh Protocol Version 3.0 session in caller-owned storage. storage, config and
 * out must be non-NULL; config must select OM_PROTOCOL_MESH3 and carry a
 * 16-byte key. On success *out aliases storage and remains valid while the
 * storage remains alive. Returns OM_OK or OM_ERR_ARG. */
OMStatus om_mesh_init(OMMeshStorage *storage, const OMConfig *config,
                      OMMesh **out);

/** Validate, admit, and process one complete IEEE 802.15.4 PSDU, including
 * its PHY FCS. received_us is the local reception timestamp; metadata and
 * event are optional. When event is non-NULL, an accepted result is copied to
 * it. An unknown Type-2 topology origin is accepted but ignored when the
 * 64-record local observation table is full, leaving event as OM_RECEIVE_NONE.
 * Returns OM_OK or a validation/admission status and never retains psdu. */
OMStatus om_mesh_receive_psdu(OMMesh *mesh, const uint8_t *psdu,
                              size_t psdu_length, uint32_t received_us,
                              const OMRxMetadata *metadata,
                              OMReceiveEvent *event);

/** Copy one complete encoded audio payload into the local transmit queue.
 * origin_us is the local timestamp used for transmit-age encoding. Returns
 * OM_OK or an argument, capability, or queue status. */
OMStatus om_mesh_submit_audio(OMMesh *mesh,
                              const uint8_t payload[MESH3_PAYLOAD_SIZE],
                              uint32_t origin_us);

/** Validate and copy a canonical clear control into the local transmit queue.
 * The type selects the exact body length and target form. Returns OM_OK,
 * OM_ERR_FULL, OM_ERR_ARG, or a protocol validation status. */
OMStatus om_mesh_submit_control(OMMesh *mesh, const OMControlTx *control);

/** Remove queued locally originated audio, preserving relays, controls, and
 * topology advertisements. A NULL mesh is ignored. */
void om_mesh_discard_local_audio(OMMesh *mesh);

/** Remove every queued outbound record. A NULL mesh is ignored. */
void om_mesh_clear_tx(OMMesh *mesh);

/** Remove and copy the next ready outbound record to out. Returns false when
 * the queue is empty, its records are not ready, or either argument is NULL. */
bool om_mesh_take_tx(OMMesh *mesh, OMTx *out);

/** Encode a queued outbound record as a complete PSDU with the PHY FCS. psdu
 * and written must be non-NULL; psdu must have capacity bytes and written
 * receives the produced length on success. This operation does not change
 * mesh or tx. */
OMStatus om_mesh_encode_tx(OMMesh *mesh, const OMTx *tx, uint8_t *psdu,
                           size_t capacity, size_t *written);

/** Report the radio result of a record returned by om_mesh_take_tx(). Only
 * topology-advertisement statistics are affected; invalid arguments are
 * ignored. */
void om_mesh_report_tx(OMMesh *mesh, const OMTx *tx, OMTxOutcome outcome);

/** Select the airtime model used for receive-time backprojection and outbound
 * transmit age. Only the OM_PHY_AIRTIME_US_PER_BYTE_* constants are valid. */
OMStatus om_mesh_set_airtime_us_per_byte(OMMesh *mesh, uint8_t us_per_byte);

/** Clear learned session state and outbound work while retaining identity,
 * capabilities, clock, key, transmit counter, and transmit sequence. */
void om_mesh_reset(OMMesh *mesh);

/** Temporarily admit replayed frames that would otherwise fail the self or
 * audio-position gates. PHY-FCS and outer CRC stay required. */
void om_mesh_set_replay_admit(OMMesh *mesh, bool enable);

/** Advance only receive-derived liveness and topology state. This never
 * schedules a local Type-2 advertisement. */
void om_mesh_receive_tick(OMMesh *mesh);

/** Advance the 20 ms PCM cadence used by the OpenMesh Protocol Version 3.0 audio session. */
void om_mesh_tick_20ms(OMMesh *mesh);

/** Start the periodic Type-2 topology-advertisement schedule at now_us. */
void om_mesh_advert_start(OMMesh *mesh, uint32_t now_us);

/** Return the next topology-advertisement preparation or send deadline, or
 * zero when no advertisement schedule is active or mesh is NULL. */
uint32_t om_mesh_next_deadline(const OMMesh *mesh);

/** Advance the Type-2 topology-advertisement schedule through now_us and
 * queue any due advertisement. */
void om_mesh_advance(OMMesh *mesh, uint32_t now_us);

/** Copy retained topology-origin records in stable slot order. Returns the
 * total count, even when capacity truncates the copied prefix. nodes may be
 * NULL with zero capacity to query the count; generation receives the current
 * generation when non-NULL. */
size_t om_mesh_copy_topology(const OMMesh *mesh, OMTopologyNode *nodes,
                             size_t capacity, uint32_t *generation);

/** Copy the smallest capacity IDs in ascending order from used, topology-valid
 * rows. Returns the total valid row count, even if capacity truncates output.
 * ids may be NULL only with zero capacity. A NULL mesh returns zero. The caller
 * serializes access to the session, as with om_mesh_copy_topology(). */
size_t om_mesh_copy_topology_ids(const OMMesh *mesh, uint32_t *ids,
                                 size_t capacity);

/** Select a used row with nonzero direct timestamp and valid RSSI. Stronger
 * RSSI wins, then smaller ID; topology_valid is not required. False leaves
 * node_id unchanged. Both arguments are required; the caller serializes access. */
bool om_mesh_strongest_direct_node(const OMMesh *mesh, uint32_t *node_id);

/** Zero and fill an OMMeshStats snapshot. A NULL mesh yields an all-zero
 * result; a NULL out is ignored. */
void om_mesh_get_stats(const OMMesh *mesh, OMMeshStats *out);

#ifdef __cplusplus
}
#endif

#endif
