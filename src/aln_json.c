#include "aln.h"
#include "aln_internal.h"

#include <stdlib.h>
#include <string.h>

static void skip_ws(struct aln_json *it) {
    while (it->p < it->end) {
        const char c = *it->p;
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            return;
        }
        ++it->p;
    }
}

static bool literal(struct aln_json *it, const char *word) {
    const size_t length = strlen(word);
    if ((size_t)(it->end - it->p) < length) {
        return false;
    }
    if (memcmp(it->p, word, length) != 0) {
        return false;
    }
    it->p += length;
    return true;
}

enum aln_status aln_json_next(struct aln_json *it, enum aln_json_kind *kind, const char **raw,
                              size_t *len, double *number) {
    if (it == nullptr || kind == nullptr) {
        return ALN_ERR_INVALID;
    }
    skip_ws(it);
    if (it->p >= it->end) {
        *kind = ALN_JSON_END;
        return ALN_OK;
    }
    const char c = *it->p;
    if (c == '{') {
        ++it->p;
        ++it->depth;
        *kind = ALN_JSON_OBJECT;
        return ALN_OK;
    }
    if (c == '[') {
        ++it->p;
        ++it->depth;
        *kind = ALN_JSON_ARRAY;
        return ALN_OK;
    }
    if (c == '}' || c == ']') {
        if (it->depth == 0u) {
            return ALN_ERR_BAD_HEADER;
        }
        ++it->p;
        --it->depth;
        *kind = ALN_JSON_END;
        return ALN_OK;
    }
    if (c == ':') {
        ++it->p;
        *kind = ALN_JSON_COLON;
        return ALN_OK;
    }
    if (c == ',') {
        ++it->p;
        *kind = ALN_JSON_COMMA;
        return ALN_OK;
    }
    if (c == '"') {
        ++it->p;
        const char *start = it->p;
        while (it->p < it->end) {
            const unsigned char value = (unsigned char)*it->p;
            if (value == '"') {
                if (raw != nullptr) {
                    *raw = start;
                }
                if (len != nullptr) {
                    *len = (size_t)(it->p - start);
                }
                ++it->p;
                *kind = ALN_JSON_STRING;
                return ALN_OK;
            }
            if (value < 0x20u) {
                return ALN_ERR_BAD_HEADER;
            }
            if (value == '\\') {
                ++it->p;
                if (it->p >= it->end) {
                    return ALN_ERR_TRUNCATED;
                }
                if (*it->p == 'u') {
                    if ((size_t)(it->end - it->p) < 5u) {
                        return ALN_ERR_TRUNCATED;
                    }
                    it->p += 4;
                }
            }
            ++it->p;
        }
        return ALN_ERR_TRUNCATED;
    }
    if (literal(it, "true")) {
        *kind = ALN_JSON_TRUE;
        return ALN_OK;
    }
    if (literal(it, "false")) {
        *kind = ALN_JSON_FALSE;
        return ALN_OK;
    }
    if (literal(it, "null")) {
        *kind = ALN_JSON_NULL;
        return ALN_OK;
    }
    const char *start = it->p;
    if (it->p < it->end && (*it->p == '-' || *it->p == '+')) {
        ++it->p;
    }
    bool digits = false;
    while (it->p < it->end) {
        const char d = *it->p;
        if (d >= '0' && d <= '9') {
            digits = true;
            ++it->p;
        } else if (d == '.' || d == 'e' || d == 'E' || d == '+' || d == '-') {
            ++it->p;
        } else {
            break;
        }
    }
    if (!digits) {
        return ALN_ERR_BAD_HEADER;
    }
    const size_t length = (size_t)(it->p - start);
    if (length >= 64u) {
        return ALN_ERR_BAD_HEADER;
    }
    char scratch[64];
    memcpy(scratch, start, length);
    scratch[length] = '\0';
    char *end = nullptr;
    const double value = strtod_l(scratch, &end, aln_c_locale());
    if (end != scratch + length) {
        return ALN_ERR_BAD_HEADER;
    }
    if (number != nullptr) {
        *number = value;
    }
    if (raw != nullptr) {
        *raw = start;
    }
    if (len != nullptr) {
        *len = length;
    }
    *kind = ALN_JSON_NUMBER;
    return ALN_OK;
}

enum aln_status aln_json_skip(struct aln_json *it, unsigned max_depth) {
    unsigned open = 0;
    for (;;) {
        enum aln_json_kind kind = ALN_JSON_END;
        const enum aln_status status = aln_json_next(it, &kind, nullptr, nullptr, nullptr);
        if (status != ALN_OK) {
            return status;
        }
        if (kind == ALN_JSON_OBJECT || kind == ALN_JSON_ARRAY) {
            ++open;
            if (open > max_depth) {
                return ALN_ERR_BAD_HEADER;
            }
            continue;
        }
        if (kind == ALN_JSON_END) {
            if (open == 0u) {
                return ALN_OK;
            }
            --open;
            if (open == 0u) {
                return ALN_OK;
            }
            continue;
        }
        if (open == 0u) {
            return ALN_OK;
        }
    }
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

enum aln_status aln_json_unescape(const char *raw, size_t len, char *out, size_t cap,
                                  size_t *out_len) {
    size_t used = 0;
    for (size_t index = 0; index < len; ++index) {
        unsigned char value = (unsigned char)raw[index];
        if (value != '\\') {
            if (used >= cap) {
                return ALN_ERR_BUFFER_SMALL;
            }
            out[used++] = (char)value;
            continue;
        }
        if (++index >= len) {
            return ALN_ERR_BAD_HEADER;
        }
        const char escape = raw[index];
        switch (escape) {
        case '"':
            value = '"';
            break;
        case '\\':
            value = '\\';
            break;
        case '/':
            value = '/';
            break;
        case 'b':
            value = '\b';
            break;
        case 'f':
            value = '\f';
            break;
        case 'n':
            value = '\n';
            break;
        case 'r':
            value = '\r';
            break;
        case 't':
            value = '\t';
            break;
        case 'u': {
            if (index + 4u >= len) {
                return ALN_ERR_BAD_HEADER;
            }
            unsigned code = 0;
            for (unsigned digit = 1; digit <= 4u; ++digit) {
                const int part = hex_value(raw[index + digit]);
                if (part < 0) {
                    return ALN_ERR_BAD_HEADER;
                }
                code = (code << 4) | (unsigned)part;
            }
            index += 4u;
            if (code >= 0xD800u && code <= 0xDFFFu) {
                return ALN_ERR_BAD_HEADER;
            }
            if (code < 0x80u) {
                if (used >= cap) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                out[used++] = (char)code;
            } else if (code < 0x800u) {
                if (used + 2u > cap) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                out[used++] = (char)(0xC0u | (code >> 6));
                out[used++] = (char)(0x80u | (code & 0x3Fu));
            } else {
                if (used + 3u > cap) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                out[used++] = (char)(0xE0u | (code >> 12));
                out[used++] = (char)(0x80u | ((code >> 6) & 0x3Fu));
                out[used++] = (char)(0x80u | (code & 0x3Fu));
            }
            continue;
        }
        default:
            return ALN_ERR_BAD_HEADER;
        }
        if (used >= cap) {
            return ALN_ERR_BUFFER_SMALL;
        }
        out[used++] = (char)value;
    }
    if (out_len != nullptr) {
        *out_len = used;
    }
    return ALN_OK;
}
