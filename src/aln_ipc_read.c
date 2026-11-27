#include "aln.h"

#include <stdlib.h>
#include <string.h>

static uint32_t load_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int64_t load_i64(const uint8_t *p) {
    uint64_t value = 0;
    for (unsigned index = 0; index < 8u; ++index) {
        value |= (uint64_t)p[index] << (8u * index);
    }
    return (int64_t)value;
}

static void *grab(struct aln_owned_table *out, size_t count, size_t size) {
    if (out->nblocks >= 64u) {
        return nullptr;
    }
    void *block = calloc(count, size);
    if (block == nullptr) {
        return nullptr;
    }
    out->blocks[out->nblocks++] = block;
    return block;
}

static bool buffer_ok(size_t body_len, int64_t offset, int64_t length) {
    return offset >= 0 && (offset & 7) == 0 && length >= 0 &&
           (uint64_t)offset + (uint64_t)length <= (uint64_t)body_len;
}

static enum aln_status fail(struct aln_schema *schema, struct aln_owned_table *out,
                            enum aln_status status) {
    aln_schema_free(schema);
    aln_owned_table_free(out);
    return status;
}

static enum aln_status decode_batch(const uint8_t *meta, size_t meta_len, const uint8_t *body,
                                    size_t body_len, struct aln_schema *schema,
                                    struct aln_owned_table *out) {
    struct aln_fb fb = {.base = meta, .len = meta_len};
    struct aln_fb_table msg = {0};
    if (!aln_fb_root(&fb, &msg)) {
        return ALN_ERR_IPC;
    }
    size_t pos = 0;
    int16_t version = 0;
    if (!aln_fb_field(&fb, &msg, 0, &pos) || !aln_fb_i16_at(&fb, pos, &version) ||
        version != 4) {
        return ALN_ERR_IPC;
    }
    uint8_t header_type = 0;
    if (!aln_fb_field(&fb, &msg, 1, &pos) || !aln_fb_u8_at(&fb, pos, &header_type) ||
        header_type != 3u) {
        return ALN_ERR_IPC;
    }
    size_t batch_pos = 0;
    if (!aln_fb_target(&fb, &msg, 2, &batch_pos)) {
        return ALN_ERR_IPC;
    }
    struct aln_fb_table batch = {0};
    if (!aln_fb_table_at(&fb, batch_pos, &batch)) {
        return ALN_ERR_IPC;
    }
    int64_t rows = 0;
    if (!aln_fb_field(&fb, &batch, 0, &pos) || !aln_fb_i64_at(&fb, pos, &rows) || rows < 0) {
        return ALN_ERR_IPC;
    }
    if (aln_fb_slot_present(&fb, &batch, 3)) {
        return ALN_ERR_UNSUPPORTED;
    }
    uint32_t node_count = 0;
    uint32_t buffer_count = 0;
    size_t nodes_data = 0;
    size_t buffers_data = 0;
    if (!aln_fb_vector(&fb, &batch, 1, &node_count, &nodes_data) ||
        node_count != (uint32_t)schema->ncols) {
        return ALN_ERR_IPC;
    }
    if (!aln_fb_vector(&fb, &batch, 2, &buffer_count, &buffers_data)) {
        return ALN_ERR_IPC;
    }
    if ((size_t)node_count > (meta_len - nodes_data) / 16u ||
        (size_t)buffer_count > (meta_len - buffers_data) / 16u) {
        return ALN_ERR_IPC;
    }
    size_t expected = 0;
    for (int64_t index = 0; index < schema->ncols; ++index) {
        const enum aln_type type = schema->fields[index].type;
        expected += (type == ALN_T_UTF8 || type == ALN_T_BINARY) ? 3u : 2u;
    }
    if ((size_t)buffer_count != expected) {
        return ALN_ERR_IPC;
    }
    const size_t n = rows > 0 ? (size_t)rows : 1u;
    out->cols = grab(out, (size_t)schema->ncols, sizeof(struct aln_column));
    if (out->cols == nullptr) {
        return ALN_ERR_NOMEM;
    }
    size_t bindex = 0;
    for (int64_t index = 0; index < schema->ncols; ++index) {
        const struct aln_schema_field *field = &schema->fields[index];
        struct aln_column *column = &out->cols[index];
        column->name = field->name;
        column->type = field->type;
        column->scale = field->scale;
        column->timezone = field->timezone;
        const size_t node_pos = nodes_data + (size_t)index * 16u;
        const int64_t node_len = load_i64(meta + node_pos);
        const int64_t null_count = load_i64(meta + node_pos + 8u);
        if (node_len != rows || null_count < 0 || null_count > rows) {
            return ALN_ERR_IPC;
        }
        const int64_t voff = load_i64(meta + buffers_data + bindex * 16u);
        const int64_t vlen = load_i64(meta + buffers_data + bindex * 16u + 8u);
        ++bindex;
        if (!buffer_ok(body_len, voff, vlen)) {
            return ALN_ERR_IPC;
        }
        uint8_t *validity = grab(out, n, 1);
        column->validity = validity;
        if (validity == nullptr) {
            return ALN_ERR_NOMEM;
        }
        if (vlen == 0) {
            memset(validity, 1, n);
            if (null_count != 0) {
                return ALN_ERR_IPC;
            }
        } else {
            const size_t need = (size_t)((rows + 7) / 8);
            if ((size_t)vlen < need) {
                return ALN_ERR_IPC;
            }
            int64_t zeros = 0;
            for (int64_t row = 0; row < rows; ++row) {
                const uint8_t bit =
                    (uint8_t)((body[voff + row / 8] >> (row % 8)) & 1u);
                validity[row] = bit;
                if (bit == 0u) {
                    ++zeros;
                }
            }
            if (zeros != null_count) {
                return ALN_ERR_IPC;
            }
        }
        switch (field->type) {
        case ALN_T_I64:
        case ALN_T_TS_US: {
            const int64_t off = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t len = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            if (!buffer_ok(body_len, off, len) ||
                (uint64_t)len < (uint64_t)rows * 8u) {
                return ALN_ERR_IPC;
            }
            int64_t *values = grab(out, n, 8);
            column->values = values;
            if (values == nullptr) {
                return ALN_ERR_NOMEM;
            }
            for (int64_t row = 0; row < rows; ++row) {
                values[row] = load_i64(body + off + (size_t)row * 8u);
            }
            break;
        }
        case ALN_T_F64: {
            const int64_t off = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t len = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            if (!buffer_ok(body_len, off, len) ||
                (uint64_t)len < (uint64_t)rows * 8u) {
                return ALN_ERR_IPC;
            }
            double *values = grab(out, n, 8);
            column->values = values;
            if (values == nullptr) {
                return ALN_ERR_NOMEM;
            }
            if (rows > 0) {
                memcpy(values, body + off, (size_t)rows * 8u);
            }
            break;
        }
        case ALN_T_BOOL: {
            const int64_t off = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t len = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            const size_t need = (size_t)((rows + 7) / 8);
            if (!buffer_ok(body_len, off, len) || (size_t)len < need) {
                return ALN_ERR_IPC;
            }
            uint8_t *values = grab(out, n, 1);
            column->values = values;
            if (values == nullptr) {
                return ALN_ERR_NOMEM;
            }
            for (int64_t row = 0; row < rows; ++row) {
                values[row] =
                    (uint8_t)((body[off + row / 8] >> (row % 8)) & 1u);
            }
            break;
        }
        case ALN_T_DATE32: {
            const int64_t off = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t len = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            if (!buffer_ok(body_len, off, len) ||
                (uint64_t)len < (uint64_t)rows * 4u) {
                return ALN_ERR_IPC;
            }
            int32_t *values = grab(out, n, 4);
            column->values = values;
            if (values == nullptr) {
                return ALN_ERR_NOMEM;
            }
            for (int64_t row = 0; row < rows; ++row) {
                values[row] = (int32_t)load_u32(body + off + (size_t)row * 4u);
            }
            break;
        }
        case ALN_T_DEC128: {
            const int64_t off = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t len = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            if (!buffer_ok(body_len, off, len) ||
                (uint64_t)len < (uint64_t)rows * 16u) {
                return ALN_ERR_IPC;
            }
            uint8_t *values = grab(out, n, 16);
            column->values = values;
            if (values == nullptr) {
                return ALN_ERR_NOMEM;
            }
            if (rows > 0) {
                memcpy(values, body + off, (size_t)rows * 16u);
            }
            break;
        }
        case ALN_T_UTF8:
        case ALN_T_BINARY: {
            const int64_t ooff = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t olen = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            const int64_t doff = load_i64(meta + buffers_data + bindex * 16u);
            const int64_t dlen = load_i64(meta + buffers_data + bindex * 16u + 8u);
            ++bindex;
            if (!buffer_ok(body_len, ooff, olen) ||
                (uint64_t)olen < (uint64_t)(rows + 1) * 4u ||
                !buffer_ok(body_len, doff, dlen)) {
                return ALN_ERR_IPC;
            }
            int32_t *offsets = grab(out, n + 1u, 4);
            column->offsets = offsets;
            if (offsets == nullptr) {
                return ALN_ERR_NOMEM;
            }
            const int32_t base = (int32_t)load_u32(body + ooff);
            int32_t previous = 0;
            for (int64_t row = 0; row <= rows; ++row) {
                const int32_t value =
                    (int32_t)load_u32(body + ooff + (size_t)row * 4u) - base;
                if (value < 0 || value < previous) {
                    return ALN_ERR_IPC;
                }
                offsets[row] = value;
                previous = value;
            }
            const size_t data_len = (size_t)offsets[rows];
            if (data_len > (size_t)dlen) {
                return ALN_ERR_IPC;
            }
            uint8_t *bytes = grab(out, data_len > 0 ? data_len : 1u, 1);
            column->bytes = bytes;
            if (bytes == nullptr) {
                return ALN_ERR_NOMEM;
            }
            if (data_len > 0) {
                memcpy(bytes, body + doff + base, data_len);
            }
            break;
        }
        }
    }
    out->table =
        (struct aln_table){.rows = rows, .ncols = schema->ncols, .cols = out->cols};
    return ALN_OK;
}

enum aln_status aln_ipc_decode(const uint8_t *wire, size_t len, struct aln_schema *schema,
                               struct aln_owned_table *out) {
    if (wire == nullptr || schema == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    memset(schema, 0, sizeof *schema);
    memset(out, 0, sizeof *out);
    size_t at = 0;
    bool have_schema = false;
    bool have_batch = false;
    for (;;) {
        if (at + 8u > len) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        if (load_u32(wire + at) != 0xFFFFFFFFu) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        const uint32_t meta_len = load_u32(wire + at + 4u);
        at += 8u;
        if (meta_len == 0u) {
            if (at != len) {
                return fail(schema, out, ALN_ERR_IPC);
            }
            break;
        }
        if (meta_len > ALN_MAX_HEADER_BYTES || (size_t)meta_len > len - at) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        const uint8_t *meta = wire + at;
        at += meta_len;
        if (!have_schema) {
            const enum aln_status status = aln_schema_decode(meta, meta_len, schema);
            if (status != ALN_OK) {
                return fail(schema, out, status);
            }
            have_schema = true;
            continue;
        }
        struct aln_fb fb = {.base = meta, .len = meta_len};
        struct aln_fb_table msg = {0};
        if (!aln_fb_root(&fb, &msg)) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        size_t pos = 0;
        int16_t version = 0;
        if (!aln_fb_field(&fb, &msg, 0, &pos) || !aln_fb_i16_at(&fb, pos, &version) ||
            version != 4) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        uint8_t header_type = 0;
        if (!aln_fb_field(&fb, &msg, 1, &pos) || !aln_fb_u8_at(&fb, pos, &header_type)) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        if (header_type == 2u) {
            return fail(schema, out, ALN_ERR_UNSUPPORTED);
        }
        if (header_type != 3u) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        int64_t body_len = 0;
        if (aln_fb_slot_present(&fb, &msg, 3)) {
            if (!aln_fb_field(&fb, &msg, 3, &pos) ||
                !aln_fb_i64_at(&fb, pos, &body_len) || body_len < 0) {
                return fail(schema, out, ALN_ERR_IPC);
            }
        }
        if ((uint64_t)body_len > (uint64_t)(len - at)) {
            return fail(schema, out, ALN_ERR_IPC);
        }
        const uint8_t *body = wire + at;
        at += (size_t)body_len;
        if (have_batch) {
            return fail(schema, out, ALN_ERR_UNSUPPORTED);
        }
        const enum aln_status status =
            decode_batch(meta, meta_len, body, (size_t)body_len, schema, out);
        if (status != ALN_OK) {
            return fail(schema, out, status);
        }
        have_batch = true;
    }
    if (!have_schema || !have_batch) {
        return fail(schema, out, ALN_ERR_IPC);
    }
    return ALN_OK;
}
