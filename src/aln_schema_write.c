#include "aln.h"

#include <string.h>

struct fbw_table {
    size_t pos;
    size_t end;
    size_t slots;
    uint16_t entries[8];
};

struct fbw_vtable {
    size_t pos;
    size_t len;
    uint8_t bytes[20];
};

struct fbw {
    struct aln_buf buf;
    struct fbw_vtable vtables[16];
    size_t nvtables;
};

static bool fbw_pad(struct fbw *w, size_t alignment) {
    while (w->buf.len % alignment != 0u) {
        const uint8_t zero = 0;
        if (aln_buf_append(&w->buf, &zero, 1) != ALN_OK) {
            return false;
        }
    }
    return true;
}

static bool fbw_zeros(struct fbw *w, size_t count) {
    return aln_buf_append_zeros(&w->buf, count) == ALN_OK;
}

static void fbw_put_u16(struct fbw *w, size_t at, uint16_t value) {
    w->buf.data[at] = (uint8_t)(value & 0xFFu);
    w->buf.data[at + 1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void fbw_put_u32(struct fbw *w, size_t at, uint32_t value) {
    for (unsigned index = 0; index < 4u; ++index) {
        w->buf.data[at + index] = (uint8_t)((value >> (8u * index)) & 0xFFu);
    }
}

static void fbw_put_i16(struct fbw *w, size_t at, int16_t value) {
    fbw_put_u16(w, at, (uint16_t)value);
}

static void fbw_put_i32(struct fbw *w, size_t at, int32_t value) {
    fbw_put_u32(w, at, (uint32_t)value);
}

static void fbw_put_i64(struct fbw *w, size_t at, int64_t value) {
    for (unsigned index = 0; index < 8u; ++index) {
        w->buf.data[at + index] = (uint8_t)(((uint64_t)value >> (8u * index)) & 0xFFu);
    }
}

static bool fbw_begin(struct fbw *w, size_t slots, struct fbw_table *table) {
    if (slots > 8u || !fbw_pad(w, 4)) {
        return false;
    }
    table->pos = w->buf.len;
    if (!fbw_zeros(w, 4)) {
        return false;
    }
    table->end = w->buf.len;
    table->slots = slots;
    for (size_t index = 0; index < slots; ++index) {
        table->entries[index] = 0;
    }
    return true;
}

static bool fbw_add_scalar(struct fbw *w, struct fbw_table *table, size_t slot, size_t size,
                           size_t align) {
    if (slot >= table->slots || !fbw_pad(w, align)) {
        return false;
    }
    const size_t field_pos = w->buf.len;
    if (!fbw_zeros(w, size)) {
        return false;
    }
    table->entries[slot] = (uint16_t)(field_pos - table->pos);
    table->end = w->buf.len;
    return true;
}

static bool fbw_add_u8(struct fbw *w, struct fbw_table *table, size_t slot, uint8_t value) {
    if (!fbw_add_scalar(w, table, slot, 1, 1)) {
        return false;
    }
    w->buf.data[table->pos + table->entries[slot]] = value;
    return true;
}

static bool fbw_add_i16(struct fbw *w, struct fbw_table *table, size_t slot, int16_t value) {
    if (!fbw_add_scalar(w, table, slot, 2, 2)) {
        return false;
    }
    fbw_put_i16(w, table->pos + table->entries[slot], value);
    return true;
}

static bool fbw_add_i32(struct fbw *w, struct fbw_table *table, size_t slot, int32_t value) {
    if (!fbw_add_scalar(w, table, slot, 4, 4)) {
        return false;
    }
    fbw_put_i32(w, table->pos + table->entries[slot], value);
    return true;
}

static bool fbw_add_i64(struct fbw *w, struct fbw_table *table, size_t slot, int64_t value) {
    if (!fbw_add_scalar(w, table, slot, 8, 8)) {
        return false;
    }
    fbw_put_i64(w, table->pos + table->entries[slot], value);
    return true;
}

static bool fbw_add_offset(struct fbw *w, struct fbw_table *table, size_t slot,
                           size_t *field_pos) {
    if (slot >= table->slots || !fbw_pad(w, 4)) {
        return false;
    }
    *field_pos = w->buf.len;
    if (!fbw_zeros(w, 4)) {
        return false;
    }
    table->entries[slot] = (uint16_t)(*field_pos - table->pos);
    table->end = w->buf.len;
    return true;
}

static bool fbw_end_table(struct fbw *w, struct fbw_table *table) {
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
    size_t vpos = 0;
    bool found = false;
    for (size_t index = 0; index < w->nvtables; ++index) {
        if (w->vtables[index].len == vlen &&
            memcmp(w->vtables[index].bytes, vtable, vlen) == 0) {
            vpos = w->vtables[index].pos;
            found = true;
            break;
        }
    }
    if (!found) {
        if (!fbw_pad(w, 2)) {
            return false;
        }
        vpos = w->buf.len;
        if (aln_buf_append(&w->buf, vtable, vlen) != ALN_OK) {
            return false;
        }
        if (w->nvtables < 16u) {
            w->vtables[w->nvtables].pos = vpos;
            w->vtables[w->nvtables].len = vlen;
            memcpy(w->vtables[w->nvtables].bytes, vtable, vlen);
            ++w->nvtables;
        }
    }
    fbw_put_i32(w, table->pos, (int32_t)((int64_t)table->pos - (int64_t)vpos));
    return true;
}

static size_t fbw_add_string(struct fbw *w, const char *text) {
    if (!fbw_pad(w, 4)) {
        return 0;
    }
    const size_t pos = w->buf.len;
    if (!fbw_zeros(w, 4)) {
        return 0;
    }
    const size_t len = strlen(text);
    fbw_put_u32(w, pos, (uint32_t)len);
    if (aln_buf_append(&w->buf, text, len) != ALN_OK) {
        return 0;
    }
    const uint8_t zero = 0;
    if (aln_buf_append(&w->buf, &zero, 1) != ALN_OK) {
        return 0;
    }
    if (!fbw_pad(w, 4)) {
        return 0;
    }
    return pos;
}

static bool fbw_add_vector(struct fbw *w, size_t count, size_t *pos, size_t *data) {
    if (!fbw_pad(w, 4)) {
        return false;
    }
    *pos = w->buf.len;
    if (!fbw_zeros(w, 4 + 4 * count)) {
        return false;
    }
    fbw_put_u32(w, *pos, (uint32_t)count);
    *data = *pos + 4;
    return true;
}

static void fbw_patch(struct fbw *w, size_t field_pos, size_t target) {
    fbw_put_u32(w, field_pos, (uint32_t)(target - field_pos));
}

static void fbw_set_element(struct fbw *w, size_t data, size_t index, size_t target) {
    fbw_patch(w, data + 4 * index, target);
}

static bool fbw_finish(struct fbw *w, size_t root) {
    if (!fbw_pad(w, 8)) {
        return false;
    }
    fbw_put_u32(w, 0, (uint32_t)root);
    return true;
}

static uint8_t type_tag(enum aln_type type) {
    switch (type) {
    case ALN_T_I64:
        return 2;
    case ALN_T_F64:
        return 3;
    case ALN_T_BINARY:
        return 4;
    case ALN_T_UTF8:
        return 5;
    case ALN_T_BOOL:
        return 6;
    case ALN_T_DEC128:
        return 7;
    case ALN_T_DATE32:
        return 8;
    case ALN_T_TS_US:
        return 10;
    }
    return 0;
}

static enum aln_status write_type(struct fbw *w, const struct aln_schema_field *field,
                                  size_t *pos) {
    struct fbw_table table;
    switch (field->type) {
    case ALN_T_I64:
        if (!fbw_begin(w, 2, &table) || !fbw_add_i32(w, &table, 0, 64) ||
            !fbw_add_u8(w, &table, 1, 1) || !fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        break;
    case ALN_T_F64:
        if (!fbw_begin(w, 1, &table) || !fbw_add_i16(w, &table, 0, 2) ||
            !fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        break;
    case ALN_T_BOOL:
    case ALN_T_UTF8:
    case ALN_T_BINARY:
        if (!fbw_begin(w, 0, &table) || !fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        break;
    case ALN_T_DEC128:
        if (field->precision < 1 || field->precision > 18 || field->scale < 0 ||
            field->scale > field->precision) {
            return ALN_ERR_UNSUPPORTED;
        }
        if (!fbw_begin(w, 3, &table) || !fbw_add_i32(w, &table, 0, field->precision) ||
            !fbw_add_i32(w, &table, 1, field->scale) ||
            !fbw_add_i32(w, &table, 2, 128) || !fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        break;
    case ALN_T_DATE32:
        if (!fbw_begin(w, 1, &table) || !fbw_add_i16(w, &table, 0, 0) ||
            !fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        break;
    case ALN_T_TS_US: {
        size_t zone_field = 0;
        const bool has_zone = field->timezone[0] != '\0';
        if (!fbw_begin(w, 2, &table) || !fbw_add_i16(w, &table, 0, 2)) {
            return ALN_ERR_NOMEM;
        }
        if (has_zone && !fbw_add_offset(w, &table, 1, &zone_field)) {
            return ALN_ERR_NOMEM;
        }
        if (!fbw_end_table(w, &table)) {
            return ALN_ERR_NOMEM;
        }
        if (has_zone) {
            const size_t zone_pos = fbw_add_string(w, field->timezone);
            if (zone_pos == 0) {
                return ALN_ERR_NOMEM;
            }
            fbw_patch(w, zone_field, zone_pos);
        }
        break;
    }
    default:
        return ALN_ERR_UNSUPPORTED;
    }
    *pos = table.pos;
    return ALN_OK;
}

enum aln_status aln_schema_build_fixture(struct aln_schema *schema) {
    if (schema == nullptr) {
        return ALN_ERR_INVALID;
    }
    memset(schema, 0, sizeof *schema);
    const size_t bytes = 8u * sizeof(struct aln_schema_field);
    const enum aln_status status = aln_buf_reserve(&schema->storage, bytes);
    if (status != ALN_OK) {
        return status;
    }
    memset(schema->storage.data, 0, bytes);
    schema->storage.len = bytes;
    schema->fields = (struct aln_schema_field *)schema->storage.data;
    schema->ncols = 8;
    static const struct {
        const char *name;
        enum aln_type type;
        int32_t precision;
        int32_t scale;
        const char *zone;
    } kFields[8] = {
        {"id", ALN_T_I64, 0, 0, ""},       {"name", ALN_T_UTF8, 0, 0, ""},
        {"score", ALN_T_F64, 0, 0, ""},    {"ok", ALN_T_BOOL, 0, 0, ""},
        {"day", ALN_T_DATE32, 0, 0, ""},   {"amount", ALN_T_DEC128, 9, 2, ""},
        {"ts", ALN_T_TS_US, 0, 0, "UTC"},  {"blob", ALN_T_BINARY, 0, 0, ""},
    };
    for (size_t index = 0; index < 8u; ++index) {
        struct aln_schema_field *field = &schema->fields[index];
        const size_t name_len = strlen(kFields[index].name);
        memcpy(field->name, kFields[index].name, name_len + 1u);
        field->type = kFields[index].type;
        field->nullable = true;
        field->precision = kFields[index].precision;
        field->scale = kFields[index].scale;
        if (kFields[index].zone[0] != '\0') {
            const size_t zone_len = strlen(kFields[index].zone);
            memcpy(field->timezone, kFields[index].zone, zone_len + 1u);
        }
    }
    return ALN_OK;
}

enum aln_status aln_schema_encode(const struct aln_schema *schema, struct aln_buf *out) {
    if (schema == nullptr || out == nullptr || schema->ncols <= 0 ||
        schema->ncols > ALN_MAX_FIELDS || schema->fields == nullptr) {
        return ALN_ERR_INVALID;
    }
    struct fbw w = {0};
    enum aln_status status = ALN_ERR_NOMEM;
    if (!fbw_zeros(&w, 4)) {
        goto done;
    }
    struct fbw_table message;
    size_t header_field = 0;
    if (!fbw_begin(&w, 4, &message) || !fbw_add_i16(&w, &message, 0, 4) ||
        !fbw_add_u8(&w, &message, 1, 1) ||
        !fbw_add_offset(&w, &message, 2, &header_field) ||
        !fbw_add_i64(&w, &message, 3, 0) || !fbw_end_table(&w, &message)) {
        goto done;
    }
    struct fbw_table schema_table;
    size_t fields_field = 0;
    if (!fbw_begin(&w, 2, &schema_table) ||
        !fbw_add_offset(&w, &schema_table, 1, &fields_field) ||
        !fbw_end_table(&w, &schema_table)) {
        goto done;
    }
    size_t fields_pos = 0;
    size_t fields_data = 0;
    if (!fbw_add_vector(&w, (size_t)schema->ncols, &fields_pos, &fields_data)) {
        goto done;
    }
    fbw_patch(&w, fields_field, fields_pos);
    for (int64_t index = 0; index < schema->ncols; ++index) {
        const struct aln_schema_field *field = &schema->fields[index];
        const uint8_t tag = type_tag(field->type);
        if (tag == 0) {
            status = ALN_ERR_UNSUPPORTED;
            goto done;
        }
        struct fbw_table field_table;
        size_t name_field = 0;
        size_t type_field = 0;
        size_t children_field = 0;
        if (!fbw_begin(&w, 6, &field_table) ||
            !fbw_add_offset(&w, &field_table, 0, &name_field) ||
            !fbw_add_u8(&w, &field_table, 1, field->nullable ? 1u : 0u) ||
            !fbw_add_u8(&w, &field_table, 2, tag) ||
            !fbw_add_offset(&w, &field_table, 3, &type_field) ||
            !fbw_add_offset(&w, &field_table, 5, &children_field) ||
            !fbw_end_table(&w, &field_table)) {
            goto done;
        }
        const size_t name_pos = fbw_add_string(&w, field->name);
        if (name_pos == 0) {
            goto done;
        }
        fbw_patch(&w, name_field, name_pos);
        size_t type_pos = 0;
        const enum aln_status type_status = write_type(&w, field, &type_pos);
        if (type_status != ALN_OK) {
            status = type_status;
            goto done;
        }
        fbw_patch(&w, type_field, type_pos);
        size_t children_pos = 0;
        size_t children_data = 0;
        if (!fbw_add_vector(&w, 0, &children_pos, &children_data)) {
            goto done;
        }
        fbw_patch(&w, children_field, children_pos);
        fbw_set_element(&w, fields_data, (size_t)index, field_table.pos);
    }
    fbw_patch(&w, header_field, schema_table.pos);
    if (!fbw_finish(&w, message.pos)) {
        goto done;
    }
    if (!fbw_pad(&w, 8)) {
        goto done;
    }
    {
        uint8_t head[8] = {0xFFu, 0xFFu, 0xFFu, 0xFFu, 0, 0, 0, 0};
        const uint32_t flat_len = (uint32_t)w.buf.len;
        for (unsigned index = 0; index < 4u; ++index) {
            head[4 + index] = (uint8_t)((flat_len >> (8u * index)) & 0xFFu);
        }
        status = aln_buf_append(out, head, sizeof head);
        if (status == ALN_OK) {
            status = aln_buf_append(out, w.buf.data, w.buf.len);
        }
    }
done:
    aln_buf_free(&w.buf);
    return status;
}
