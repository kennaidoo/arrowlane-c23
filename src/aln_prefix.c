#include "aln.h"

#include <string.h>

static void put_u16(uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_u32(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
    out[2] = (uint8_t)((value >> 16) & 0xFFu);
    out[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static void put_u64(uint8_t *out, uint64_t value) {
    for (unsigned index = 0; index < 8u; ++index) {
        out[index] = (uint8_t)((value >> (8u * index)) & 0xFFu);
    }
}

static uint16_t get_u16(const uint8_t *in) {
    return (uint16_t)((uint16_t)in[0] | ((uint16_t)in[1] << 8));
}

static uint32_t get_u32(const uint8_t *in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) |
           ((uint32_t)in[3] << 24);
}

static uint64_t get_u64(const uint8_t *in) {
    uint64_t value = 0;
    for (unsigned index = 0; index < 8u; ++index) {
        value |= (uint64_t)in[index] << (8u * index);
    }
    return value;
}

void aln_prefix_write(uint8_t *out, const struct aln_frame *frame) {
    memcpy(out, "ALN1", 4);
    out[4] = (uint8_t)ALN_FORMAT_VERSION;
    out[5] = frame->lane;
    put_u16(out + 6, frame->flags);
    put_u64(out + 8, frame->payload_len);
    put_u64(out + 16, frame->uncompressed_len);
    put_u64(out + 24, frame->rows);
    put_u32(out + 32, frame->crc);
    put_u16(out + 36, frame->header_len);
}

enum aln_status aln_prefix_read(const uint8_t *wire, size_t len, struct aln_frame *out,
                                size_t *header_offset) {
    if (wire == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (len < ALN_PREFIX_BYTES) {
        return ALN_ERR_TRUNCATED;
    }
    if (memcmp(wire, "ALN1", 4) != 0) {
        return ALN_ERR_BAD_MAGIC;
    }
    if (wire[4] != (uint8_t)ALN_FORMAT_VERSION) {
        return ALN_ERR_BAD_VERSION;
    }
    const uint8_t lane = wire[5];
    if (lane < (uint8_t)ALN_LANE_JSON || lane > (uint8_t)ALN_LANE_SHM) {
        return ALN_ERR_UNKNOWN_LANE;
    }
    const uint64_t payload_len = get_u64(wire + 8);
    const uint64_t uncompressed_len = get_u64(wire + 16);
    if (payload_len > ALN_MAX_PAYLOAD_BYTES || uncompressed_len > ALN_MAX_UNCOMPRESSED_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    const uint16_t header_len = get_u16(wire + 36);
    if ((uint64_t)ALN_PREFIX_BYTES + (uint64_t)header_len > (uint64_t)len) {
        return ALN_ERR_TRUNCATED;
    }
    *out = (struct aln_frame){
        .lane = lane,
        .flags = get_u16(wire + 6),
        .rows = get_u64(wire + 24),
        .payload_len = payload_len,
        .uncompressed_len = uncompressed_len,
        .crc = get_u32(wire + 32),
        .header_len = header_len,
        .header = wire + ALN_PREFIX_BYTES,
        .payload = nullptr,
    };
    if (header_offset != nullptr) {
        *header_offset = ALN_PREFIX_BYTES;
    }
    return ALN_OK;
}
