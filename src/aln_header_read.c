#include "aln.h"

#include <stdlib.h>
#include <string.h>

enum {
    SEEN_MEDIA = 1u << 0,
    SEEN_PRODUCER = 1u << 1,
    SEEN_CODEC = 1u << 2,
    SEEN_SEGMENT = 1u << 3,
    SEEN_SCHEMA = 1u << 4,
    SEEN_NCOLS = 1u << 5,
    SEEN_CHUNK = 1u << 6,
};

static bool key_is(const char *raw, size_t len, const char *name) {
    const size_t name_len = strlen(name);
    return name_len == len && memcmp(raw, name, len) == 0;
}

static bool text_ok(const char *raw, size_t len) {
    return memchr(raw, '\\', len) == nullptr && memchr(raw, '\0', len) == nullptr;
}

static bool copy_text(char *out, size_t cap, const char *raw, size_t len) {
    if (len >= cap) {
        return false;
    }
    memcpy(out, raw, len);
    out[len] = '\0';
    return true;
}

static bool parse_u64(const char *raw, size_t len, uint64_t *out) {
    if (len == 0u || len >= 32u) {
        return false;
    }
    for (size_t index = 0; index < len; ++index) {
        if (raw[index] < '0' || raw[index] > '9') {
            return false;
        }
    }
    char scratch[32];
    memcpy(scratch, raw, len);
    scratch[len] = '\0';
    char *end = nullptr;
    const unsigned long long value = strtoull(scratch, &end, 10);
    if (end != scratch + len) {
        return false;
    }
    *out = (uint64_t)value;
    return true;
}

static bool hex32(const char *raw, size_t len) {
    if (len != 32u) {
        return false;
    }
    for (size_t index = 0; index < 32u; ++index) {
        const char c = raw[index];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

static enum aln_status read_chunk(struct aln_json *it, struct aln_header_reader *out) {
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    enum aln_status status = aln_json_next(it, &kind, &raw, &len, &number);
    if (status != ALN_OK) {
        return status;
    }
    if (kind != ALN_JSON_OBJECT) {
        return ALN_ERR_BAD_HEADER;
    }
    unsigned seen = 0;
    for (;;) {
        status = aln_json_next(it, &kind, &raw, &len, &number);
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
        if (key_is(key, key_len, "id")) {
            status = aln_json_next(it, &kind, &raw, &len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & 1u) != 0u || !hex32(raw, len)) {
                return ALN_ERR_BAD_HEADER;
            }
            memcpy(out->chunk_id, raw, 32u);
            out->chunk_id[32] = '\0';
            seen |= 1u;
        } else if (key_is(key, key_len, "index")) {
            status = aln_json_next(it, &kind, &raw, &len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_NUMBER || (seen & 2u) != 0u ||
                !parse_u64(raw, len, &out->chunk_index)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= 2u;
        } else if (key_is(key, key_len, "last")) {
            status = aln_json_next(it, &kind, &raw, &len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if ((seen & 4u) != 0u || (kind != ALN_JSON_TRUE && kind != ALN_JSON_FALSE)) {
                return ALN_ERR_BAD_HEADER;
            }
            out->chunk_last = (kind == ALN_JSON_TRUE);
            seen |= 4u;
        } else {
            return ALN_ERR_BAD_HEADER;
        }
    }
    if (it->depth != 1u) {
        return ALN_ERR_TRUNCATED;
    }
    if (seen != 7u) {
        return ALN_ERR_BAD_HEADER;
    }
    out->has_chunk = true;
    return ALN_OK;
}

enum aln_status aln_header_read(const char *header, size_t len, struct aln_header_reader *out) {
    if (header == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    memset(out, 0, sizeof *out);
    struct aln_json it = {.p = header, .end = header + len, .depth = 0};
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t raw_len = 0;
    double number = 0.0;
    enum aln_status status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
    if (status != ALN_OK) {
        return status;
    }
    if (kind != ALN_JSON_OBJECT) {
        return ALN_ERR_BAD_HEADER;
    }
    unsigned seen = 0;
    for (;;) {
        status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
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
        const size_t key_len = raw_len;
        status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
        if (status != ALN_OK) {
            return status;
        }
        if (kind != ALN_JSON_COLON) {
            return ALN_ERR_BAD_HEADER;
        }
        if (key_is(key, key_len, "media_type")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & SEEN_MEDIA) != 0u ||
                !text_ok(raw, raw_len) ||
                !copy_text(out->media_type, sizeof out->media_type, raw, raw_len)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= SEEN_MEDIA;
        } else if (key_is(key, key_len, "producer")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & SEEN_PRODUCER) != 0u ||
                !text_ok(raw, raw_len) ||
                !copy_text(out->producer, sizeof out->producer, raw, raw_len)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= SEEN_PRODUCER;
        } else if (key_is(key, key_len, "codec")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & SEEN_CODEC) != 0u ||
                !text_ok(raw, raw_len) ||
                !copy_text(out->codec, sizeof out->codec, raw, raw_len)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= SEEN_CODEC;
        } else if (key_is(key, key_len, "segment")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & SEEN_SEGMENT) != 0u ||
                !text_ok(raw, raw_len) ||
                !copy_text(out->segment, sizeof out->segment, raw, raw_len)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= SEEN_SEGMENT;
        } else if (key_is(key, key_len, "schema")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_STRING || (seen & SEEN_SCHEMA) != 0u ||
                !text_ok(raw, raw_len)) {
                return ALN_ERR_BAD_HEADER;
            }
            out->schema = raw;
            out->schema_len = raw_len;
            seen |= SEEN_SCHEMA;
        } else if (key_is(key, key_len, "ncols")) {
            status = aln_json_next(&it, &kind, &raw, &raw_len, &number);
            if (status != ALN_OK) {
                return status;
            }
            if (kind != ALN_JSON_NUMBER || (seen & SEEN_NCOLS) != 0u ||
                !parse_u64(raw, raw_len, &out->ncols)) {
                return ALN_ERR_BAD_HEADER;
            }
            seen |= SEEN_NCOLS;
        } else if (key_is(key, key_len, "chunk")) {
            if ((seen & SEEN_CHUNK) != 0u) {
                return ALN_ERR_BAD_HEADER;
            }
            status = read_chunk(&it, out);
            if (status != ALN_OK) {
                return status;
            }
            seen |= SEEN_CHUNK;
        } else {
            status = aln_json_skip(&it, 8);
            if (status != ALN_OK) {
                return status;
            }
        }
    }
    if (it.depth != 0u) {
        return ALN_ERR_TRUNCATED;
    }
    if ((seen & (SEEN_MEDIA | SEEN_SCHEMA | SEEN_NCOLS)) !=
        (SEEN_MEDIA | SEEN_SCHEMA | SEEN_NCOLS)) {
        return ALN_ERR_BAD_HEADER;
    }
    return ALN_OK;
}
