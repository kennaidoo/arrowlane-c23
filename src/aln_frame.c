#include "aln.h"

#include <string.h>

static const char *lane_media_type(enum aln_lane lane) {
    switch (lane) {
    case ALN_LANE_JSON:
        return "application/x-ndjson";
    case ALN_LANE_IPC:
        return "application/vnd.apache.arrow.stream";
    case ALN_LANE_IPC_ZSTD:
        return "application/vnd.apache.arrow.stream";
    case ALN_LANE_SHM:
        return "application/vnd.arrowlane.shm";
    }
    return nullptr;
}

enum aln_status aln_frame_write(struct aln_buf *out, enum aln_lane lane, uint16_t flags,
                                uint64_t rows, uint64_t ncols, uint64_t uncompressed_len,
                                const uint8_t *payload, size_t payload_len,
                                const char *schema_b64, const struct aln_header *header) {
    if (out == nullptr || schema_b64 == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (payload == nullptr && payload_len != 0u) {
        return ALN_ERR_INVALID;
    }
    if (payload_len > ALN_MAX_PAYLOAD_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    const char *media_type = lane_media_type(lane);
    if (media_type == nullptr) {
        return ALN_ERR_UNKNOWN_LANE;
    }
    const bool zstd = lane == ALN_LANE_IPC_ZSTD;
    struct aln_header default_header;
    if (header == nullptr) {
        default_header = (struct aln_header){
            .media_type = media_type,
            .ncols = ncols,
            .producer = ALN_PRODUCER,
            .schema_b64 = schema_b64,
            .codec = zstd ? "zstd" : nullptr,
            .zstd_level = zstd ? 3 : -1,
            .segment = nullptr,
            .has_chunk = false,
        };
        header = &default_header;
    }
    char header_text[ALN_MAX_HEADER_BYTES + 1u];
    const size_t header_len = aln_header_write(header_text, sizeof header_text, header);
    if (header_len == 0u) {
        return ALN_ERR_OVERSIZE;
    }
    const uint32_t crc = aln_crc32(payload, payload_len);
    const struct aln_frame frame = {
        .lane = (uint8_t)lane,
        .flags = flags,
        .rows = rows,
        .payload_len = payload_len,
        .uncompressed_len = uncompressed_len,
        .crc = crc,
        .header_len = (uint16_t)header_len,
    };
    uint8_t prefix[ALN_PREFIX_BYTES];
    aln_prefix_write(prefix, &frame);
    enum aln_status status = aln_buf_append(out, prefix, sizeof prefix);
    if (status != ALN_OK) {
        return status;
    }
    status = aln_buf_append(out, header_text, header_len);
    if (status != ALN_OK) {
        return status;
    }
    return aln_buf_append(out, payload, payload_len);
}

enum aln_status aln_frame_read(const uint8_t *wire, size_t len, struct aln_frame *out,
                               size_t *header_offset) {
    if (wire == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    struct aln_frame frame = {0};
    size_t offset = 0;
    enum aln_status status = aln_prefix_read(wire, len, &frame, &offset);
    if (status != ALN_OK) {
        return status;
    }
    const uint64_t expected = (uint64_t)offset + (uint64_t)frame.header_len + frame.payload_len;
    if (expected != (uint64_t)len) {
        return ALN_ERR_TRUNCATED;
    }
    struct aln_header_reader reader = {0};
    status = aln_header_read((const char *)(wire + offset), frame.header_len, &reader);
    if (status != ALN_OK) {
        return ALN_ERR_BAD_HEADER;
    }
    const uint8_t *payload = wire + offset + frame.header_len;
    if (aln_crc32(payload, (size_t)frame.payload_len) != frame.crc) {
        return ALN_ERR_CHECKSUM;
    }
    frame.header = wire + offset;
    frame.payload = payload;
    *out = frame;
    if (header_offset != nullptr) {
        *header_offset = offset;
    }
    return ALN_OK;
}
