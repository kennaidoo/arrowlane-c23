#include "aln.h"

#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/types.h>

static const char *chunk_media(enum aln_lane lane) {
    switch (lane) {
        case ALN_LANE_JSON:
            return "application/x-ndjson";
        case ALN_LANE_IPC:
        case ALN_LANE_IPC_ZSTD:
            return "application/vnd.apache.arrow.stream";
        case ALN_LANE_SHM:
            return "application/vnd.arrowlane.shm";
    }
    return nullptr;
}

static bool make_chunk_id(char id[33]) {
    unsigned char bytes[16];
    if (getrandom(bytes, sizeof bytes, 0) != (ssize_t)sizeof bytes) {
        return false;
    }
    static const char kHex[] = "0123456789abcdef";
    for (size_t index = 0; index < 16u; ++index) {
        id[index * 2u] = kHex[bytes[index] >> 4];
        id[index * 2u + 1u] = kHex[bytes[index] & 0x0Fu];
    }
    id[32] = '\0';
    return true;
}

static void slice_column(const struct aln_column *src, int64_t start,
                         struct aln_column *out) {
    *out = *src;
    if (src->validity != nullptr) {
        out->validity = src->validity + start;
    }
    switch (src->type) {
        case ALN_T_I64:
        case ALN_T_F64:
        case ALN_T_TS_US:
            out->values = (const uint8_t *)src->values + (size_t)start * 8u;
            break;
        case ALN_T_DATE32:
            out->values = (const uint8_t *)src->values + (size_t)start * 4u;
            break;
        case ALN_T_DEC128:
            out->values = (const uint8_t *)src->values + (size_t)start * 16u;
            break;
        case ALN_T_BOOL:
            out->values = (const uint8_t *)src->values + start;
            break;
        case ALN_T_UTF8:
        case ALN_T_BINARY:
            out->offsets = src->offsets + start;
            break;
    }
}

static enum aln_status encode_chunk(enum aln_lane lane, const struct aln_table *sub,
                                    const struct aln_schema *schema, struct aln_buf *payload,
                                    struct aln_buf *raw, uint64_t *uncompressed) {
    enum aln_status status;
    switch (lane) {
        case ALN_LANE_JSON:
            status = aln_json_encode(sub, payload);
            *uncompressed = (uint64_t)payload->len;
            break;
        case ALN_LANE_IPC:
            status = aln_ipc_encode(sub, schema, payload);
            *uncompressed = (uint64_t)payload->len;
            break;
        case ALN_LANE_IPC_ZSTD:
            status = aln_ipc_encode(sub, schema, raw);
            if (status == ALN_OK) {
                status = aln_zstd_encode(raw->data, raw->len, 3, payload);
            }
            *uncompressed = (uint64_t)raw->len;
            break;
        default:
            status = ALN_ERR_UNSUPPORTED;
            break;
    }
    return status;
}

enum aln_status aln_chunks_pack(const struct aln_table *table, enum aln_lane lane,
                                uint32_t rows_per_chunk, struct aln_buf *out) {
    if (table == nullptr || out == nullptr || table->rows <= 0 || table->ncols <= 0 ||
        table->ncols > 8 || rows_per_chunk == 0u || rows_per_chunk > 10'000'000u) {
        return ALN_ERR_INVALID;
    }
    const char *media = chunk_media(lane);
    if (media == nullptr) {
        return ALN_ERR_UNKNOWN_LANE;
    }
    if (lane == ALN_LANE_SHM) {
        return ALN_ERR_UNSUPPORTED;
    }
    struct aln_schema schema = {0};
    struct aln_buf schema_message = {0};
    char schema_b64[2048];
    enum aln_status status = aln_schema_build_fixture(&schema);
    if (status == ALN_OK) {
        status = aln_schema_encode(&schema, &schema_message);
    }
    if (status == ALN_OK) {
        const size_t encoded = aln_base64_encode(schema_message.data, schema_message.len,
                                                 schema_b64, sizeof schema_b64);
        if (encoded == 0u) {
            status = ALN_ERR_BUFFER_SMALL;
        }
    }
    char id[33];
    if (status == ALN_OK && !make_chunk_id(id)) {
        status = ALN_ERR_IO;
    }
    int64_t start = 0;
    uint64_t index = 0;
    while (status == ALN_OK && start < table->rows) {
        int64_t count = table->rows - start;
        if (count > (int64_t)rows_per_chunk) {
            count = (int64_t)rows_per_chunk;
        }
        struct aln_buf payload = {0};
        struct aln_buf raw = {0};
        uint64_t uncompressed = 0;
        struct aln_column cols[8];
        for (;;) {
            for (int64_t col = 0; col < table->ncols; ++col) {
                slice_column(&table->cols[col], start, &cols[col]);
            }
            const struct aln_table sub = {
                .rows = count, .ncols = table->ncols, .cols = cols};
            status = encode_chunk(lane, &sub, &schema, &payload, &raw, &uncompressed);
            if (status != ALN_OK) {
                break;
            }
            if (payload.len <= ALN_MAX_PAYLOAD_BYTES) {
                break;
            }
            aln_buf_free(&payload);
            aln_buf_free(&raw);
            if (count == 1) {
                status = ALN_ERR_OVERSIZE;
                break;
            }
            count /= 2;
        }
        if (status == ALN_OK) {
            if (index >= ALN_MAX_CHUNKS) {
                status = ALN_ERR_OVERSIZE;
            } else {
                const struct aln_header header = {
                    .media_type = media,
                    .ncols = (uint64_t)table->ncols,
                    .producer = ALN_PRODUCER,
                    .schema_b64 = schema_b64,
                    .codec = lane == ALN_LANE_IPC_ZSTD ? "zstd" : nullptr,
                    .zstd_level = lane == ALN_LANE_IPC_ZSTD ? 3 : -1,
                    .has_chunk = true,
                    .chunk_id = id,
                    .chunk_index = index,
                    .chunk_last = (start + count == table->rows),
                };
                status = aln_frame_write(out, lane, 0, (uint64_t)count,
                                         (uint64_t)table->ncols, uncompressed, payload.data,
                                         payload.len, schema_b64, &header);
                start += count;
                ++index;
            }
        }
        aln_buf_free(&payload);
        aln_buf_free(&raw);
    }
    aln_buf_free(&schema_message);
    aln_schema_free(&schema);
    return status;
}

enum aln_status aln_chunks_open(const uint8_t *wire, size_t len,
                                struct aln_chunk_reader *out) {
    if (wire == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    memset(out, 0, sizeof *out);
    size_t offset = 0;
    uint64_t index = 0;
    bool saw_last = false;
    char id[33] = {0};
    while (offset < len) {
        struct aln_frame frame;
        size_t header_offset = 0;
        if (aln_prefix_read(wire + offset, len - offset, &frame, &header_offset) != ALN_OK) {
            return ALN_ERR_BAD_HEADER;
        }
        if (header_offset > len - offset ||
            (size_t)frame.header_len > len - offset - header_offset) {
            return ALN_ERR_BAD_HEADER;
        }
        struct aln_header_reader header;
        if (aln_header_read((const char *)wire + offset + header_offset, frame.header_len,
                            &header) != ALN_OK ||
            !header.has_chunk) {
            return ALN_ERR_BAD_HEADER;
        }
        if (index == 0) {
            memcpy(id, header.chunk_id, sizeof id);
        } else if (strcmp(id, header.chunk_id) != 0) {
            return ALN_ERR_BAD_HEADER;
        }
        if (header.chunk_index != index || saw_last) {
            return ALN_ERR_BAD_HEADER;
        }
        if (header.chunk_last) {
            saw_last = true;
        }
        const size_t total = ALN_PREFIX_BYTES + (size_t)frame.header_len +
                             (size_t)frame.payload_len;
        if (total > len - offset) {
            return ALN_ERR_BAD_HEADER;
        }
        offset += total;
        ++index;
    }
    if (index == 0 || !saw_last || index > ALN_MAX_CHUNKS) {
        return ALN_ERR_BAD_HEADER;
    }
    out->wire = wire;
    out->len = len;
    out->offset = 0;
    out->chunks = index;
    out->saw_last = true;
    memcpy(out->id, id, sizeof out->id);
    return ALN_OK;
}

enum aln_status aln_chunks_next(struct aln_chunk_reader *reader) {
    if (reader == nullptr || reader->wire == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (reader->offset >= reader->len) {
        return ALN_ERR_TRUNCATED;
    }
    struct aln_frame frame;
    size_t header_offset = 0;
    const enum aln_status status =
        aln_prefix_read(reader->wire + reader->offset, reader->len - reader->offset, &frame,
                        &header_offset);
    if (status != ALN_OK) {
        return status;
    }
    reader->frame = frame;
    reader->offset +=
        ALN_PREFIX_BYTES + (size_t)frame.header_len + (size_t)frame.payload_len;
    return ALN_OK;
}
