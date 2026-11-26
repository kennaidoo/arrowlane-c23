#include "aln.h"

static const char *lane_media(enum aln_lane lane) {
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

enum aln_status aln_pack(const struct aln_table *table, enum aln_lane lane, int level,
                         struct aln_buf *out) {
    if (table == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    const char *media = lane_media(lane);
    if (media == nullptr) {
        return ALN_ERR_UNKNOWN_LANE;
    }
    struct aln_schema schema = {0};
    struct aln_buf schema_message = {0};
    struct aln_buf raw = {0};
    struct aln_buf payload = {0};
    char schema_b64[2048];
    size_t b64_len = 0;
    enum aln_status status = aln_schema_build_fixture(&schema);
    if (status == ALN_OK) {
        status = aln_schema_encode(&schema, &schema_message);
    }
    if (status == ALN_OK) {
        b64_len = aln_base64_encode(schema_message.data, schema_message.len, schema_b64,
                                    sizeof schema_b64);
        if (b64_len == 0u) {
            status = ALN_ERR_BUFFER_SMALL;
        }
    }
    uint64_t uncompressed = 0;
    if (status == ALN_OK) {
        switch (lane) {
        case ALN_LANE_JSON:
            status = aln_json_encode(table, &payload);
            uncompressed = payload.len;
            break;
        case ALN_LANE_IPC:
            status = aln_ipc_encode(table, &schema, &payload);
            uncompressed = payload.len;
            break;
        case ALN_LANE_IPC_ZSTD:
            status = aln_ipc_encode(table, &schema, &raw);
            if (status == ALN_OK) {
                status = aln_zstd_encode(raw.data, raw.len, level, &payload);
            }
            uncompressed = raw.len;
            break;
        case ALN_LANE_SHM:
            status = ALN_ERR_UNSUPPORTED;
            break;
        }
    }
    if (status == ALN_OK) {
        const struct aln_header header = {
            .media_type = media,
            .ncols = (uint64_t)table->ncols,
            .producer = ALN_PRODUCER,
            .schema_b64 = schema_b64,
            .codec = lane == ALN_LANE_IPC_ZSTD ? "zstd" : nullptr,
            .zstd_level = lane == ALN_LANE_IPC_ZSTD ? level : -1,
        };
        status = aln_frame_write(out, lane, 0, (uint64_t)table->rows, (uint64_t)table->ncols,
                                 uncompressed, payload.data, payload.len, schema_b64, &header);
    }
    aln_buf_free(&payload);
    aln_buf_free(&raw);
    aln_buf_free(&schema_message);
    aln_schema_free(&schema);
    return status;
}
