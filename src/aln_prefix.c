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
