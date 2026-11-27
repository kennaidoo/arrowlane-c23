#include "aln.h"

#include <string.h>

static enum aln_status fail(struct aln_schema *out, enum aln_status status) {
    aln_schema_free(out);
    return status;
}

static enum aln_status read_type(const struct aln_fb *fb, const struct aln_fb_table *field,
                                 uint8_t tag, struct aln_schema_field *out) {
    size_t type_pos = 0;
    if (!aln_fb_target(fb, field, 3, &type_pos)) {
        return ALN_ERR_SCHEMA;
    }
    struct aln_fb_table type = {0};
    if (!aln_fb_table_at(fb, type_pos, &type)) {
        return ALN_ERR_SCHEMA;
    }
    size_t pos = 0;
    switch (tag) {
    case 2: { /* Int */
        int32_t bits = 0;
        uint8_t sign = 0;
        if (!aln_fb_field(fb, &type, 0, &pos) || !aln_fb_i32_at(fb, pos, &bits)) {
            return ALN_ERR_SCHEMA;
        }
        if (aln_fb_slot_present(fb, &type, 1)) {
            if (!aln_fb_field(fb, &type, 1, &pos) || !aln_fb_u8_at(fb, pos, &sign)) {
                return ALN_ERR_SCHEMA;
            }
        }
        if (bits != 64 || sign == 0u) {
            return ALN_ERR_UNSUPPORTED;
        }
        out->type = ALN_T_I64;
        return ALN_OK;
    }
    case 3: { /* FloatingPoint */
        int16_t precision = 0;
        if (!aln_fb_field(fb, &type, 0, &pos) || !aln_fb_i16_at(fb, pos, &precision)) {
            return ALN_ERR_SCHEMA;
        }
        if (precision != 2) {
            return ALN_ERR_UNSUPPORTED;
        }
        out->type = ALN_T_F64;
        return ALN_OK;
    }
    case 4: /* Binary */
        out->type = ALN_T_BINARY;
        return ALN_OK;
    case 5: /* Utf8 */
        out->type = ALN_T_UTF8;
        return ALN_OK;
    case 6: /* Bool */
        out->type = ALN_T_BOOL;
        return ALN_OK;
    case 7: { /* Decimal */
        int32_t precision = 0;
        int32_t scale = 0;
        int32_t bits = 128;
        if (!aln_fb_field(fb, &type, 0, &pos) || !aln_fb_i32_at(fb, pos, &precision)) {
            return ALN_ERR_SCHEMA;
        }
        if (!aln_fb_field(fb, &type, 1, &pos) || !aln_fb_i32_at(fb, pos, &scale)) {
            return ALN_ERR_SCHEMA;
        }
        if (aln_fb_slot_present(fb, &type, 2)) {
            if (!aln_fb_field(fb, &type, 2, &pos) || !aln_fb_i32_at(fb, pos, &bits)) {
                return ALN_ERR_SCHEMA;
            }
        }
        if (precision < 1 || precision > 18 || scale < 0 || scale > precision || bits != 128) {
            return ALN_ERR_UNSUPPORTED;
        }
        out->type = ALN_T_DEC128;
        out->precision = precision;
        out->scale = scale;
        return ALN_OK;
    }
    case 8: { /* Date */
        int16_t unit = 1;
        if (aln_fb_slot_present(fb, &type, 0)) {
            if (!aln_fb_field(fb, &type, 0, &pos) || !aln_fb_i16_at(fb, pos, &unit)) {
                return ALN_ERR_SCHEMA;
            }
        }
        if (unit != 0) {
            return ALN_ERR_UNSUPPORTED;
        }
        out->type = ALN_T_DATE32;
        return ALN_OK;
    }
    case 10: { /* Timestamp */
        int16_t unit = 0;
        if (aln_fb_slot_present(fb, &type, 0)) {
            if (!aln_fb_field(fb, &type, 0, &pos) || !aln_fb_i16_at(fb, pos, &unit)) {
                return ALN_ERR_SCHEMA;
            }
        }
        if (unit != 2) {
            return ALN_ERR_UNSUPPORTED;
        }
        if (aln_fb_slot_present(fb, &type, 1)) {
            const char *zone = nullptr;
            size_t zone_len = 0;
            if (!aln_fb_string(fb, &type, 1, &zone, &zone_len) || zone_len >= ALN_MAX_NAME) {
                return ALN_ERR_SCHEMA;
            }
            memcpy(out->timezone, zone, zone_len);
            out->timezone[zone_len] = '\0';
        }
        out->type = ALN_T_TS_US;
        return ALN_OK;
    }
    default:
        return ALN_ERR_UNSUPPORTED;
    }
}

enum aln_status aln_schema_decode(const uint8_t *message, size_t len, struct aln_schema *out) {
    if (message == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    memset(out, 0, sizeof *out);
    struct aln_fb fb = {.base = message, .len = len};
    if (len >= 4u && message[0] == 0xFFu && message[1] == 0xFFu && message[2] == 0xFFu &&
        message[3] == 0xFFu) {
        int32_t meta = 0;
        if (!aln_fb_i32_at(&fb, 4, &meta) || meta < 0) {
            return ALN_ERR_SCHEMA;
        }
        const size_t meta_len = (size_t)meta;
        if (meta_len + 8u > len) {
            return ALN_ERR_SCHEMA;
        }
        fb.base = message + 8;
        fb.len = meta_len;
    }
    struct aln_fb_table msg = {0};
    if (!aln_fb_root(&fb, &msg)) {
        return ALN_ERR_SCHEMA;
    }
    size_t pos = 0;
    int16_t version = 0;
    if (!aln_fb_field(&fb, &msg, 0, &pos) || !aln_fb_i16_at(&fb, pos, &version) || version != 4) {
        return ALN_ERR_SCHEMA;
    }
    uint8_t header_type = 0;
    if (!aln_fb_field(&fb, &msg, 1, &pos) || !aln_fb_u8_at(&fb, pos, &header_type) ||
        header_type != 1u) {
        return ALN_ERR_SCHEMA;
    }
    int64_t body = 0;
    if (aln_fb_slot_present(&fb, &msg, 3)) {
        if (!aln_fb_field(&fb, &msg, 3, &pos) || !aln_fb_i64_at(&fb, pos, &body) ||
            body != 0) {
            return ALN_ERR_SCHEMA;
        }
    }
    size_t schema_pos = 0;
    if (!aln_fb_target(&fb, &msg, 2, &schema_pos)) {
        return ALN_ERR_SCHEMA;
    }
    struct aln_fb_table schema = {0};
    if (!aln_fb_table_at(&fb, schema_pos, &schema)) {
        return ALN_ERR_SCHEMA;
    }
    int16_t endian = 0;
    if (aln_fb_slot_present(&fb, &schema, 0)) {
        if (!aln_fb_field(&fb, &schema, 0, &pos) || !aln_fb_i16_at(&fb, pos, &endian) ||
            endian != 0) {
            return ALN_ERR_SCHEMA;
        }
    }
    uint32_t count = 0;
    size_t data = 0;
    if (!aln_fb_vector(&fb, &schema, 1, &count, &data) || count > ALN_MAX_FIELDS) {
        return ALN_ERR_SCHEMA;
    }
    const size_t bytes = (size_t)count * sizeof(struct aln_schema_field);
    if (bytes > 0u) {
        const enum aln_status status = aln_buf_reserve(&out->storage, bytes);
        if (status != ALN_OK) {
            return status;
        }
        memset(out->storage.data, 0, bytes);
        out->storage.len = bytes;
    }
    out->fields = (struct aln_schema_field *)out->storage.data;
    for (uint32_t index = 0; index < count; ++index) {
        size_t field_pos = 0;
        if (!aln_fb_element(&fb, data, index, &field_pos)) {
            return fail(out, ALN_ERR_SCHEMA);
        }
        if (field_pos < data + (size_t)count * 4u) {
            return fail(out, ALN_ERR_SCHEMA);
        }
        struct aln_fb_table field = {0};
        if (!aln_fb_table_at(&fb, field_pos, &field)) {
            return fail(out, ALN_ERR_SCHEMA);
        }
        struct aln_schema_field *slot = &out->fields[index];
        const char *name = nullptr;
        size_t name_len = 0;
        if (!aln_fb_string(&fb, &field, 0, &name, &name_len) || name_len == 0u ||
            name_len >= ALN_MAX_NAME) {
            return fail(out, ALN_ERR_SCHEMA);
        }
        memcpy(slot->name, name, name_len);
        slot->name[name_len] = '\0';
        uint8_t nullable = 0;
        if (aln_fb_slot_present(&fb, &field, 1)) {
            if (!aln_fb_field(&fb, &field, 1, &pos) || !aln_fb_u8_at(&fb, pos, &nullable)) {
                return fail(out, ALN_ERR_SCHEMA);
            }
        }
        slot->nullable = nullable != 0u;
        uint8_t tag = 0;
        if (!aln_fb_field(&fb, &field, 2, &pos) || !aln_fb_u8_at(&fb, pos, &tag)) {
            return fail(out, ALN_ERR_SCHEMA);
        }
        if (aln_fb_slot_present(&fb, &field, 4)) {
            return fail(out, ALN_ERR_UNSUPPORTED);
        }
        uint32_t children = 0;
        size_t children_data = 0;
        if (aln_fb_slot_present(&fb, &field, 5)) {
            if (!aln_fb_vector(&fb, &field, 5, &children, &children_data) || children != 0u) {
                return fail(out, ALN_ERR_UNSUPPORTED);
            }
        }
        const enum aln_status status = read_type(&fb, &field, tag, slot);
        if (status != ALN_OK) {
            return fail(out, status);
        }
    }
    out->ncols = (int64_t)count;
    return ALN_OK;
}

void aln_schema_free(struct aln_schema *schema) {
    if (schema == nullptr) {
        return;
    }
    aln_buf_free(&schema->storage);
    memset(schema, 0, sizeof *schema);
}
