#include "aln.h"

#include <stdlib.h>
#include <string.h>

static bool utf8_valid(const uint8_t *text, size_t len) {
    size_t index = 0;
    while (index < len) {
        const uint8_t lead = text[index];
        if (lead < 0x80u) {
            ++index;
            continue;
        }
        size_t extra = 0;
        uint32_t code = 0;
        uint32_t minimum = 0;
        if (lead >= 0xC2u && lead <= 0xDFu) {
            extra = 1;
            code = lead & 0x1Fu;
            minimum = 0x80u;
        } else if (lead >= 0xE0u && lead <= 0xEFu) {
            extra = 2;
            code = lead & 0x0Fu;
            minimum = 0x800u;
        } else if (lead >= 0xF0u && lead <= 0xF4u) {
            extra = 3;
            code = lead & 0x07u;
            minimum = 0x10000u;
        } else {
            return false;
        }
        if (extra > len - index - 1u) {
            return false;
        }
        for (size_t step = 1; step <= extra; ++step) {
            const uint8_t next = text[index + step];
            if ((next & 0xC0u) != 0x80u) {
                return false;
            }
            code = (code << 6) | (next & 0x3Fu);
        }
        if (code < minimum || code > 0x10FFFFu ||
            (code >= 0xD800u && code <= 0xDFFFu)) {
            return false;
        }
        index += extra + 1u;
    }
    return true;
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

static bool parse_date(const char *text, size_t len, int32_t *out) {
    if (len != 10u || text[4] != '-' || text[7] != '-') {
        return false;
    }
    for (size_t index = 0; index < 10u; ++index) {
        if (index == 4u || index == 7u) {
            continue;
        }
        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
    }
    const int year = (text[0] - '0') * 1000 + (text[1] - '0') * 100 + (text[2] - '0') * 10 +
                     (text[3] - '0');
    const unsigned month = (unsigned)((text[5] - '0') * 10 + (text[6] - '0'));
    const unsigned day = (unsigned)((text[8] - '0') * 10 + (text[9] - '0'));
    if (month < 1u || month > 12u || day < 1u || day > aln_days_in_month(year, month)) {
        return false;
    }
    *out = aln_days_from_civil(year, month, day);
    return true;
}

static bool parse_decimal(const char *text, size_t len, int32_t scale, int64_t *out) {
    if (scale < 0 || scale > 19) {
        return false;
    }
    size_t index = 0;
    bool negative = false;
    if (index < len && text[index] == '-') {
        negative = true;
        ++index;
    }
    if (index >= len) {
        return false;
    }
    uint64_t whole = 0;
    bool any = false;
    while (index < len && text[index] >= '0' && text[index] <= '9') {
        whole = whole * 10u + (uint64_t)(text[index] - '0');
        any = true;
        ++index;
    }
    int64_t fraction = 0;
    int32_t digits = 0;
    if (index < len && text[index] == '.') {
        ++index;
        while (index < len && text[index] >= '0' && text[index] <= '9') {
            if (digits >= scale) {
                return false;
            }
            fraction = fraction * 10 + (text[index] - '0');
            ++digits;
            ++index;
        }
    }
    if (!any || index != len) {
        return false;
    }
    while (digits < scale) {
        fraction *= 10;
        ++digits;
    }
    const uint64_t power = aln_pow10((unsigned)scale);
    if (power == 0u || whole > (uint64_t)INT64_MAX / power) {
        return false;
    }
    const int64_t value = (int64_t)(whole * power) + fraction;
    *out = negative ? -value : value;
    return true;
}

static bool parse_timestamp(const char *text, size_t len, int64_t *out) {
    if (len < 19u || text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' ||
        text[16] != ':') {
        return false;
    }
    for (size_t index = 0; index < 19u; ++index) {
        if (index == 4u || index == 7u || index == 10u || index == 13u || index == 16u) {
            continue;
        }
        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
    }
    const int year = (text[0] - '0') * 1000 + (text[1] - '0') * 100 + (text[2] - '0') * 10 +
                     (text[3] - '0');
    const unsigned month = (unsigned)((text[5] - '0') * 10 + (text[6] - '0'));
    const unsigned day = (unsigned)((text[8] - '0') * 10 + (text[9] - '0'));
    const unsigned hour = (unsigned)((text[11] - '0') * 10 + (text[12] - '0'));
    const unsigned minute = (unsigned)((text[14] - '0') * 10 + (text[15] - '0'));
    const unsigned second = (unsigned)((text[17] - '0') * 10 + (text[18] - '0'));
    if (month < 1u || month > 12u || day < 1u || day > aln_days_in_month(year, month) ||
        hour > 23u || minute > 59u || second > 59u) {
        return false;
    }
    size_t index = 19;
    int64_t fraction = 0;
    int32_t digits = 0;
    if (index < len && text[index] == '.') {
        ++index;
        while (index < len && text[index] >= '0' && text[index] <= '9') {
            if (digits < 6) {
                fraction = fraction * 10 + (text[index] - '0');
                ++digits;
            }
            ++index;
        }
        if (digits == 0) {
            return false;
        }
        while (digits < 6) {
            fraction *= 10;
            ++digits;
        }
    }
    if (index < len) {
        if (len - index == 6u && text[index] == '+' && text[index + 1] == '0' &&
            text[index + 2] == '0' && text[index + 3] == ':' && text[index + 4] == '0' &&
            text[index + 5] == '0') {
            index += 6u;
        } else if (len - index == 1u && text[index] == 'Z') {
            index += 1u;
        } else {
            return false;
        }
    }
    if (index != len) {
        return false;
    }
    *out = aln_micros_from_civil(year, month, day, hour, minute, second) + fraction;
    return true;
}

static enum aln_status tagged_body(struct aln_json *it, const char *tag, const char **text,
                                   size_t *text_len) {
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    bool has_tag = false;
    bool has_value = false;
    for (;;) {
        enum aln_status status = aln_json_next(it, &kind, &raw, &len, &number);
        if (status != ALN_OK) {
            return status;
        }
        if (kind == ALN_JSON_END) {
            break;
        }
        if (kind == ALN_JSON_COMMA) {
            continue;
        }
        if (kind != ALN_JSON_STRING) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *key = raw;
        const size_t key_len = len;
        status = aln_json_next(it, &kind, &raw, &len, &number);
        if (status != ALN_OK) {
            return status;
        }
        if (kind != ALN_JSON_COLON) {
            return ALN_ERR_BAD_HEADER;
        }
        if (key_len == 1u && key[0] == '$') {
            status = aln_json_next(it, &kind, &raw, &len, &number);
            if (status != ALN_OK) {
                return status;
            }
            const size_t tag_len = strlen(tag);
            if (kind != ALN_JSON_STRING || len != tag_len || memcmp(raw, tag, tag_len) != 0 ||
                has_tag) {
                return ALN_ERR_BAD_HEADER;
            }
            has_tag = true;
        } else if (key_len == 1u && key[0] == 'v') {
            status = aln_json_next(it, &kind, &raw, &len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || has_value) {
                return ALN_ERR_BAD_HEADER;
            }
            *text = raw;
            *text_len = len;
            has_value = true;
        } else {
            return ALN_ERR_BAD_HEADER;
        }
    }
    if (it->depth != 1u || !has_tag || !has_value) {
        return ALN_ERR_BAD_HEADER;
    }
    return ALN_OK;
}

static enum aln_status parse_value(struct aln_json *it, const struct aln_schema_field *field,
                                   struct aln_column *column, int64_t row,
                                   struct aln_buf *bytes) {
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    enum aln_status status = aln_json_next(it, &kind, &raw, &len, &number);
    if (status != ALN_OK) {
        return status;
    }
    uint8_t *validity = (uint8_t *)column->validity;
    if (kind == ALN_JSON_NULL) {
        validity[row] = 0;
        if (field->type == ALN_T_UTF8 || field->type == ALN_T_BINARY) {
            ((int32_t *)column->offsets)[row + 1] = (int32_t)bytes->len;
        }
        return ALN_OK;
    }
    validity[row] = 1;
    switch (field->type) {
    case ALN_T_I64: {
        if (kind != ALN_JSON_NUMBER || len == 0u || len >= 32u) {
            return ALN_ERR_BAD_HEADER;
        }
        size_t index = 0;
        if (raw[index] == '-') {
            ++index;
        }
        if (index == len) {
            return ALN_ERR_BAD_HEADER;
        }
        for (; index < len; ++index) {
            if (raw[index] < '0' || raw[index] > '9') {
                return ALN_ERR_BAD_HEADER;
            }
        }
        char scratch[32];
        memcpy(scratch, raw, len);
        scratch[len] = '\0';
        char *end = nullptr;
        const long long value = strtoll(scratch, &end, 10);
        if (end != scratch + len) {
            return ALN_ERR_BAD_HEADER;
        }
        ((int64_t *)column->values)[row] = (int64_t)value;
        return ALN_OK;
    }
    case ALN_T_F64:
        if (kind != ALN_JSON_NUMBER) {
            return ALN_ERR_BAD_HEADER;
        }
        ((double *)column->values)[row] = number;
        return ALN_OK;
    case ALN_T_BOOL:
        if (kind != ALN_JSON_TRUE && kind != ALN_JSON_FALSE) {
            return ALN_ERR_BAD_HEADER;
        }
        ((uint8_t *)column->values)[row] = kind == ALN_JSON_TRUE ? 1u : 0u;
        return ALN_OK;
    case ALN_T_UTF8: {
        if (kind != ALN_JSON_STRING) {
            return ALN_ERR_BAD_HEADER;
        }
        char scratch[4096];
        size_t out_len = 0;
        status = aln_json_unescape(raw, len, scratch, sizeof scratch, &out_len);
        if (status != ALN_OK) {
            return ALN_ERR_BAD_HEADER;
        }
        if (aln_buf_append(bytes, scratch, out_len) != ALN_OK) {
            return ALN_ERR_NOMEM;
        }
        ((int32_t *)column->offsets)[row + 1] = (int32_t)bytes->len;
        return ALN_OK;
    }
    case ALN_T_BINARY: {
        if (kind != ALN_JSON_OBJECT) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *text = nullptr;
        size_t text_len = 0;
        status = tagged_body(it, "bin", &text, &text_len);
        if (status != ALN_OK) {
            return status;
        }
        unsigned char decoded[4096];
        const size_t decoded_len = aln_base64_decode(text, text_len, decoded, sizeof decoded);
        if (decoded_len == 0u && text_len != 0u) {
            return ALN_ERR_BAD_HEADER;
        }
        if (aln_buf_append(bytes, decoded, decoded_len) != ALN_OK) {
            return ALN_ERR_NOMEM;
        }
        ((int32_t *)column->offsets)[row + 1] = (int32_t)bytes->len;
        return ALN_OK;
    }
    case ALN_T_DATE32: {
        if (kind != ALN_JSON_OBJECT) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *text = nullptr;
        size_t text_len = 0;
        status = tagged_body(it, "date", &text, &text_len);
        if (status != ALN_OK) {
            return status;
        }
        int32_t days = 0;
        if (!parse_date(text, text_len, &days)) {
            return ALN_ERR_BAD_HEADER;
        }
        ((int32_t *)column->values)[row] = days;
        return ALN_OK;
    }
    case ALN_T_DEC128: {
        if (kind != ALN_JSON_OBJECT) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *text = nullptr;
        size_t text_len = 0;
        status = tagged_body(it, "dec", &text, &text_len);
        if (status != ALN_OK) {
            return status;
        }
        int64_t raw_value = 0;
        if (!parse_decimal(text, text_len, field->scale, &raw_value)) {
            return ALN_ERR_BAD_HEADER;
        }
        uint8_t *slot = (uint8_t *)column->values + (size_t)row * 16u;
        const uint64_t bits = (uint64_t)raw_value;
        for (unsigned index = 0; index < 8u; ++index) {
            slot[index] = (uint8_t)((bits >> (8u * index)) & 0xFFu);
        }
        const uint8_t fill = raw_value < 0 ? 0xFFu : 0x00u;
        for (unsigned index = 8u; index < 16u; ++index) {
            slot[index] = fill;
        }
        return ALN_OK;
    }
    case ALN_T_TS_US: {
        if (kind != ALN_JSON_OBJECT) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *text = nullptr;
        size_t text_len = 0;
        status = tagged_body(it, "ts", &text, &text_len);
        if (status != ALN_OK) {
            return status;
        }
        int64_t micros = 0;
        if (!parse_timestamp(text, text_len, &micros)) {
            return ALN_ERR_BAD_HEADER;
        }
        ((int64_t *)column->values)[row] = micros;
        return ALN_OK;
    }
    }
    return ALN_ERR_BAD_HEADER;
}

static enum aln_status parse_line(const struct aln_schema *schema, const char *start,
                                  const char *end, int64_t row, struct aln_owned_table *out,
                                  struct aln_buf *bytes) {
    struct aln_json it = {.p = start, .end = end, .depth = 0};
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    enum aln_status status = aln_json_next(&it, &kind, &raw, &len, &number);
    if (status != ALN_OK) {
        return status;
    }
    if (kind != ALN_JSON_OBJECT) {
        return ALN_ERR_BAD_HEADER;
    }
    uint64_t seen = 0;
    const uint64_t full =
        schema->ncols == 64 ? ~0ull : ((1ull << (unsigned)schema->ncols) - 1ull);
    for (;;) {
        status = aln_json_next(&it, &kind, &raw, &len, &number);
        if (status != ALN_OK) {
            return status;
        }
        if (kind == ALN_JSON_END) {
            break;
        }
        if (kind == ALN_JSON_COMMA) {
            continue;
        }
        if (kind != ALN_JSON_STRING) {
            return ALN_ERR_BAD_HEADER;
        }
        const char *key = raw;
        const size_t key_len = len;
        status = aln_json_next(&it, &kind, &raw, &len, &number);
        if (status != ALN_OK) {
            return status;
        }
        if (kind != ALN_JSON_COLON) {
            return ALN_ERR_BAD_HEADER;
        }
        int col = -1;
        for (int64_t index = 0; index < schema->ncols; ++index) {
            const char *name = schema->fields[index].name;
            if (strlen(name) == key_len && memcmp(name, key, key_len) == 0) {
                col = (int)index;
                break;
            }
        }
        if (col < 0 || (seen & (1ull << (unsigned)col)) != 0) {
            return ALN_ERR_BAD_HEADER;
        }
        seen |= 1ull << (unsigned)col;
        status = parse_value(&it, &schema->fields[col], &out->cols[col], row, &bytes[col]);
        if (status != ALN_OK) {
            return status;
        }
    }
    if (it.depth != 0u || seen != full) {
        return ALN_ERR_BAD_HEADER;
    }
    return ALN_OK;
}

enum aln_status aln_json_decode(const struct aln_schema *schema, const uint8_t *payload,
                                size_t len, struct aln_owned_table *out) {
    if (schema == nullptr || out == nullptr || schema->fields == nullptr ||
        schema->ncols < 1 || schema->ncols > ALN_MAX_FIELDS) {
        return ALN_ERR_INVALID;
    }
    if (payload == nullptr && len != 0u) {
        return ALN_ERR_INVALID;
    }
    if (len > ALN_MAX_UNCOMPRESSED_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    if (!utf8_valid(payload, len)) {
        return ALN_ERR_BAD_HEADER;
    }
    for (size_t index = 0; index < len; ++index) {
        const uint8_t byte = payload[index];
        if (byte < 0x20u && byte != '\n' && byte != '\r' && byte != '\t') {
            return ALN_ERR_BAD_HEADER;
        }
    }
    memset(out, 0, sizeof *out);
    int64_t rows = 0;
    if (len > 0u) {
        rows = 1;
        for (size_t index = 0; index < len; ++index) {
            if (payload[index] == '\n') {
                ++rows;
            }
        }
        if (payload[len - 1u] == '\n') {
            --rows;
        }
    }
    const size_t n = rows > 0 ? (size_t)rows : 1u;
    out->cols = grab(out, (size_t)schema->ncols, sizeof(struct aln_column));
    if (out->cols == nullptr) {
        aln_owned_table_free(out);
        return ALN_ERR_NOMEM;
    }
    struct aln_buf bytes[ALN_MAX_FIELDS] = {0};
    enum aln_status status = ALN_OK;
    for (int64_t index = 0; index < schema->ncols; ++index) {
        const struct aln_schema_field *field = &schema->fields[index];
        struct aln_column *column = &out->cols[index];
        column->name = field->name;
        column->type = field->type;
        column->scale = field->scale;
        column->timezone = field->timezone;
        uint8_t *validity = grab(out, n, 1);
        column->validity = validity;
        if (validity == nullptr) {
            status = ALN_ERR_NOMEM;
            break;
        }
        switch (field->type) {
        case ALN_T_I64:
        case ALN_T_TS_US:
            column->values = grab(out, n, 8);
            if (column->values == nullptr) {
                status = ALN_ERR_NOMEM;
            }
            break;
        case ALN_T_F64:
            column->values = grab(out, n, 8);
            if (column->values == nullptr) {
                status = ALN_ERR_NOMEM;
            }
            break;
        case ALN_T_BOOL:
            column->values = grab(out, n, 1);
            if (column->values == nullptr) {
                status = ALN_ERR_NOMEM;
            }
            break;
        case ALN_T_UTF8:
        case ALN_T_BINARY: {
            int32_t *offsets = grab(out, n + 1u, sizeof(int32_t));
            column->offsets = offsets;
            if (offsets == nullptr) {
                status = ALN_ERR_NOMEM;
            } else {
                offsets[0] = 0;
            }
            break;
        }
        case ALN_T_DATE32:
            column->values = grab(out, n, 4);
            if (column->values == nullptr) {
                status = ALN_ERR_NOMEM;
            }
            break;
        case ALN_T_DEC128:
            column->values = grab(out, n, 16);
            if (column->values == nullptr) {
                status = ALN_ERR_NOMEM;
            }
            break;
        default:
            status = ALN_ERR_UNSUPPORTED;
            break;
        }
        if (status != ALN_OK) {
            break;
        }
    }
    if (status == ALN_OK && rows > 0) {
        const uint8_t *cursor = payload;
        const uint8_t *limit = payload + len;
        for (int64_t row = 0; row < rows; ++row) {
            const uint8_t *line_end = memchr(cursor, '\n', (size_t)(limit - cursor));
            if (line_end == nullptr) {
                line_end = limit;
            }
            status = parse_line(schema, (const char *)cursor, (const char *)line_end, row, out,
                                bytes);
            if (status != ALN_OK) {
                break;
            }
            cursor = line_end < limit ? line_end + 1 : limit;
        }
    }
    if (status != ALN_OK) {
        for (int64_t index = 0; index < schema->ncols; ++index) {
            aln_buf_free(&bytes[index]);
        }
        aln_owned_table_free(out);
        return status;
    }
    for (int64_t index = 0; index < schema->ncols; ++index) {
        if (schema->fields[index].type == ALN_T_UTF8 ||
            schema->fields[index].type == ALN_T_BINARY) {
            struct aln_column *column = &out->cols[index];
            column->bytes = bytes[index].data;
            if (bytes[index].data != nullptr) {
                if (out->nblocks >= 64u) {
                    aln_buf_free(&bytes[index]);
                    aln_owned_table_free(out);
                    return ALN_ERR_NOMEM;
                }
                out->blocks[out->nblocks++] = bytes[index].data;
            }
        }
    }
    out->table = (struct aln_table){
        .rows = rows, .ncols = schema->ncols, .cols = out->cols};
    return ALN_OK;
}

void aln_owned_table_free(struct aln_owned_table *table) {
    if (table == nullptr) {
        return;
    }
    for (size_t index = 0; index < table->nblocks; ++index) {
        free(table->blocks[index]);
    }
    memset(table, 0, sizeof *table);
}
