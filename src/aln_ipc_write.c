#include "aln.h"

#include <string.h>

struct ibw_table {
    size_t pos;
    size_t end;
    size_t slots;
    uint16_t entries[8];
};

struct ibw {
    struct aln_buf buf;
};

struct ipc_buffer {
    int64_t offset;
    int64_t length;
};

static bool ibw_pad(struct ibw *w, size_t alignment) {
    while (w->buf.len % alignment != 0u) {
        const uint8_t zero = 0;
        if (aln_buf_append(&w->buf, &zero, 1) != ALN_OK) {
            return false;
        }
    }
    return true;
}

static bool ibw_zeros(struct ibw *w, size_t count) {
    return aln_buf_append_zeros(&w->buf, count) == ALN_OK;
}

static void ibw_put_u16(struct ibw *w, size_t at, uint16_t value) {
    w->buf.data[at] = (uint8_t)(value & 0xFFu);
    w->buf.data[at + 1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void ibw_put_u32(struct ibw *w, size_t at, uint32_t value) {
    for (unsigned index = 0; index < 4u; ++index) {
        w->buf.data[at + index] = (uint8_t)((value >> (8u * index)) & 0xFFu);
    }
}

static void ibw_put_i32(struct ibw *w, size_t at, int32_t value) {
    ibw_put_u32(w, at, (uint32_t)value);
}

static void ibw_put_i64(struct ibw *w, size_t at, int64_t value) {
    for (unsigned index = 0; index < 8u; ++index) {
        w->buf.data[at + index] = (uint8_t)(((uint64_t)value >> (8u * index)) & 0xFFu);
    }
}

static bool ibw_begin(struct ibw *w, size_t slots, struct ibw_table *table) {
    if (slots > 8u || !ibw_pad(w, 4)) {
        return false;
    }
    table->pos = w->buf.len;
    if (!ibw_zeros(w, 4)) {
        return false;
    }
    table->end = w->buf.len;
    table->slots = slots;
    for (size_t index = 0; index < slots; ++index) {
        table->entries[index] = 0;
    }
    return true;
}

static bool ibw_add_scalar(struct ibw *w, struct ibw_table *table, size_t slot, size_t size,
                           size_t align) {
    if (slot >= table->slots || !ibw_pad(w, align)) {
        return false;
    }
    const size_t field_pos = w->buf.len;
    if (!ibw_zeros(w, size)) {
        return false;
    }
    table->entries[slot] = (uint16_t)(field_pos - table->pos);
    table->end = w->buf.len;
    return true;
}

static bool ibw_add_u8(struct ibw *w, struct ibw_table *table, size_t slot, uint8_t value) {
    if (!ibw_add_scalar(w, table, slot, 1, 1)) {
        return false;
    }
    w->buf.data[table->pos + table->entries[slot]] = value;
    return true;
}

static bool ibw_add_i16(struct ibw *w, struct ibw_table *table, size_t slot, int16_t value) {
    if (!ibw_add_scalar(w, table, slot, 2, 2)) {
        return false;
    }
    ibw_put_u16(w, table->pos + table->entries[slot], (uint16_t)value);
    return true;
}

static bool ibw_add_i64(struct ibw *w, struct ibw_table *table, size_t slot, int64_t value) {
    if (!ibw_add_scalar(w, table, slot, 8, 8)) {
        return false;
    }
    ibw_put_i64(w, table->pos + table->entries[slot], value);
    return true;
}

static bool ibw_add_offset(struct ibw *w, struct ibw_table *table, size_t slot,
                           size_t *field_pos) {
    if (slot >= table->slots || !ibw_pad(w, 4)) {
        return false;
    }
    *field_pos = w->buf.len;
    if (!ibw_zeros(w, 4)) {
        return false;
    }
    table->entries[slot] = (uint16_t)(*field_pos - table->pos);
    table->end = w->buf.len;
    return true;
}

static bool ibw_end_table(struct ibw *w, struct ibw_table *table) {
    const size_t table_size = table->end - table->pos;
    uint8_t vtable[4 + 2 * 8];
    const size_t vlen = 4 + 2 * table->slots;
    memset(vtable, 0, sizeof vtable);
    vtable[0] = (uint8_t)(vlen & 0xFFu);
    vtable[1] = (uint8_t)((vlen >> 8) & 0xFFu);
    vtable[2] = (uint8_t)(table_size & 0xFFu);
    vtable[3] = (uint8_t)((table_size >> 8) & 0xFFu);
    for (size_t index = 0; index < table->slots; ++index) {
        vtable[4 + 2 * index] = (uint8_t)(table->entries[index] & 0xFFu);
        vtable[5 + 2 * index] = (uint8_t)((table->entries[index] >> 8) & 0xFFu);
    }
    if (!ibw_pad(w, 2)) {
        return false;
    }
    const size_t vpos = w->buf.len;
    if (aln_buf_append(&w->buf, vtable, vlen) != ALN_OK) {
        return false;
    }
    ibw_put_i32(w, table->pos, (int32_t)((int64_t)table->pos - (int64_t)vpos));
    return true;
}

static bool ibw_add_struct_vector(struct ibw *w, size_t count, size_t size, size_t align,
                                  size_t *pos, size_t *data) {
    while ((w->buf.len + 4u) % align != 0u) {
        const uint8_t zero = 0;
        if (aln_buf_append(&w->buf, &zero, 1) != ALN_OK) {
            return false;
        }
    }
    *pos = w->buf.len;
    if (!ibw_zeros(w, 4 + count * size)) {
        return false;
    }
    ibw_put_u32(w, *pos, (uint32_t)count);
    *data = *pos + 4;
    return true;
}

static void ibw_patch(struct ibw *w, size_t field_pos, size_t target) {
    ibw_put_u32(w, field_pos, (uint32_t)(target - field_pos));
}

static bool ibw_finish(struct ibw *w, size_t root) {
    if (!ibw_pad(w, 8)) {
        return false;
    }
    ibw_put_u32(w, 0, (uint32_t)root);
    return true;
}

static bool body_add(struct aln_buf *body, struct ipc_buffer *buffers, size_t *count,
                     size_t length, uint8_t **out) {
    while (body->len % 8u != 0u) {
        const uint8_t zero = 0;
        if (aln_buf_append(body, &zero, 1) != ALN_OK) {
            return false;
        }
    }
    buffers[*count].offset = (int64_t)body->len;
    buffers[*count].length = (int64_t)length;
    ++*count;
    if (aln_buf_append_zeros(body, length) != ALN_OK) {
        return false;
    }
    *out = body->data + body->len - length;
    return true;
}

static void store_i32(uint8_t *out, int32_t value) {
    for (unsigned index = 0; index < 4u; ++index) {
        out[index] = (uint8_t)((uint32_t)value >> (8u * index));
    }
}

static void store_i64(uint8_t *out, int64_t value) {
    for (unsigned index = 0; index < 8u; ++index) {
        out[index] = (uint8_t)((uint64_t)value >> (8u * index));
    }
}

enum aln_status aln_ipc_encode(const struct aln_table *table, const struct aln_schema *schema,
                               struct aln_buf *out) {
    if (table == nullptr || schema == nullptr || out == nullptr || table->cols == nullptr ||
        table->ncols != schema->ncols || table->ncols < 1 || table->ncols > ALN_MAX_FIELDS ||
        table->rows < 0) {
        return ALN_ERR_INVALID;
    }
    for (int64_t index = 0; index < table->ncols; ++index) {
        if (table->cols[index].type != schema->fields[index].type) {
            return ALN_ERR_INVALID;
        }
    }
    enum aln_status status = aln_schema_encode(schema, out);
    if (status != ALN_OK) {
        return status;
    }
    struct aln_buf body = {0};
    struct ipc_buffer buffers[256] = {0};
    size_t nbuf = 0;
    int64_t null_counts[ALN_MAX_FIELDS] = {0};
    for (int64_t index = 0; index < table->ncols; ++index) {
        const struct aln_column *column = &table->cols[index];
        int64_t nulls = 0;
        if (column->validity != nullptr) {
            for (int64_t row = 0; row < table->rows; ++row) {
                if (column->validity[row] == 0u) {
                    ++nulls;
                }
            }
        }
        null_counts[index] = nulls;
        uint8_t *validity = nullptr;
        const size_t validity_len = nulls > 0 ? (size_t)((table->rows + 7) / 8) : 0u;
        if (!body_add(&body, buffers, &nbuf, validity_len, &validity)) {
            status = ALN_ERR_NOMEM;
            goto done;
        }
        if (validity_len > 0u) {
            memset(validity, 0, validity_len);
            for (int64_t row = 0; row < table->rows; ++row) {
                if (column->validity[row] != 0u) {
                    validity[row / 8] |= (uint8_t)(1u << (row % 8));
                }
            }
        }
        switch (column->type) {
        case ALN_T_I64:
        case ALN_T_TS_US: {
            uint8_t *values = nullptr;
            const size_t len = (size_t)table->rows * 8u;
            if (!body_add(&body, buffers, &nbuf, len, &values)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            for (int64_t row = 0; row < table->rows; ++row) {
                store_i64(values + (size_t)row * 8u,
                          ((const int64_t *)column->values)[row]);
            }
            break;
        }
        case ALN_T_F64: {
            uint8_t *values = nullptr;
            const size_t len = (size_t)table->rows * 8u;
            if (!body_add(&body, buffers, &nbuf, len, &values)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            memcpy(values, column->values, len);
            break;
        }
        case ALN_T_BOOL: {
            uint8_t *values = nullptr;
            const size_t len = (size_t)((table->rows + 7) / 8);
            if (!body_add(&body, buffers, &nbuf, len, &values)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            memset(values, 0, len);
            for (int64_t row = 0; row < table->rows; ++row) {
                if (((const uint8_t *)column->values)[row] != 0u) {
                    values[row / 8] |= (uint8_t)(1u << (row % 8));
                }
            }
            break;
        }
        case ALN_T_DATE32: {
            uint8_t *values = nullptr;
            const size_t len = (size_t)table->rows * 4u;
            if (!body_add(&body, buffers, &nbuf, len, &values)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            for (int64_t row = 0; row < table->rows; ++row) {
                store_i32(values + (size_t)row * 4u,
                          ((const int32_t *)column->values)[row]);
            }
            break;
        }
        case ALN_T_DEC128: {
            uint8_t *values = nullptr;
            const size_t len = (size_t)table->rows * 16u;
            if (!body_add(&body, buffers, &nbuf, len, &values)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            memcpy(values, column->values, len);
            break;
        }
        case ALN_T_UTF8:
        case ALN_T_BINARY: {
            uint8_t *offsets = nullptr;
            const size_t offsets_len = (size_t)(table->rows + 1) * 4u;
            if (!body_add(&body, buffers, &nbuf, offsets_len, &offsets)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            for (int64_t row = 0; row <= table->rows; ++row) {
                store_i32(offsets + (size_t)row * 4u, column->offsets[row]);
            }
            const size_t data_len =
                table->rows > 0 ? (size_t)column->offsets[table->rows] : 0u;
            uint8_t *data = nullptr;
            if (!body_add(&body, buffers, &nbuf, data_len, &data)) {
                status = ALN_ERR_NOMEM;
                goto done;
            }
            if (data_len > 0u) {
                memcpy(data, column->bytes, data_len);
            }
            break;
        }
        }
    }
    while (body.len % 8u != 0u) {
        const uint8_t zero = 0;
        if (aln_buf_append(&body, &zero, 1) != ALN_OK) {
            status = ALN_ERR_NOMEM;
            goto done;
        }
    }
    {
        struct ibw w = {0};
        if (!ibw_zeros(&w, 4)) {
            aln_buf_free(&w.buf);
            status = ALN_ERR_NOMEM;
            goto done;
        }
        struct ibw_table message;
        struct ibw_table record;
        size_t header_field = 0;
        size_t nodes_field = 0;
        size_t buffers_field = 0;
        if (!ibw_begin(&w, 4, &message) || !ibw_add_i16(&w, &message, 0, 4) ||
            !ibw_add_u8(&w, &message, 1, 3) ||
            !ibw_add_offset(&w, &message, 2, &header_field) ||
            !ibw_add_i64(&w, &message, 3, (int64_t)body.len) ||
            !ibw_end_table(&w, &message) || !ibw_begin(&w, 3, &record) ||
            !ibw_add_i64(&w, &record, 0, table->rows) ||
            !ibw_add_offset(&w, &record, 1, &nodes_field) ||
            !ibw_add_offset(&w, &record, 2, &buffers_field) ||
            !ibw_end_table(&w, &record)) {
            aln_buf_free(&w.buf);
            status = ALN_ERR_NOMEM;
            goto done;
        }
        size_t nodes_pos = 0;
        size_t nodes_data = 0;
        if (!ibw_add_struct_vector(&w, (size_t)table->ncols, 16u, 8u, &nodes_pos, &nodes_data)) {
            aln_buf_free(&w.buf);
            status = ALN_ERR_NOMEM;
            goto done;
        }
        for (int64_t index = 0; index < table->ncols; ++index) {
            ibw_put_i64(&w, nodes_data + (size_t)index * 16u, table->rows);
            ibw_put_i64(&w, nodes_data + (size_t)index * 16u + 8u, null_counts[index]);
        }
        ibw_patch(&w, nodes_field, nodes_pos);
        size_t buffers_pos = 0;
        size_t buffers_data = 0;
        if (!ibw_add_struct_vector(&w, nbuf, 16u, 8u, &buffers_pos, &buffers_data)) {
            aln_buf_free(&w.buf);
            status = ALN_ERR_NOMEM;
            goto done;
        }
        for (size_t index = 0; index < nbuf; ++index) {
            ibw_put_i64(&w, buffers_data + index * 16u, buffers[index].offset);
            ibw_put_i64(&w, buffers_data + index * 16u + 8u, buffers[index].length);
        }
        ibw_patch(&w, buffers_field, buffers_pos);
        ibw_patch(&w, header_field, record.pos);
        if (!ibw_finish(&w, message.pos)) {
            aln_buf_free(&w.buf);
            status = ALN_ERR_NOMEM;
            goto done;
        }
        uint8_t head[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0, 0, 0, 0};
        const uint32_t metadata_len = (uint32_t)w.buf.len;
        for (unsigned index = 0; index < 4u; ++index) {
            head[4 + index] = (uint8_t)((metadata_len >> (8u * index)) & 0xFFu);
        }
        status = aln_buf_append(out, head, sizeof head);
        if (status == ALN_OK) {
            status = aln_buf_append(out, w.buf.data, w.buf.len);
        }
        if (status == ALN_OK) {
            status = aln_buf_append(out, body.data, body.len);
        }
        if (status == ALN_OK) {
            const uint8_t eos[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0, 0, 0, 0};
            status = aln_buf_append(out, eos, sizeof eos);
        }
        aln_buf_free(&w.buf);
    }
done:
    aln_buf_free(&body);
    return status;
}
