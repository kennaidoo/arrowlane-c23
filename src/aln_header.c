#include "aln.h"

#include <stdio.h>
#include <string.h>

/* Header text fields are ASCII and never need escaping. Reject anything else
 * instead of carrying a 64 KiB escape buffer on the stack. */
static bool plain_text(const char *text) {
    for (const unsigned char *cursor = (const unsigned char *)text; *cursor != 0u; ++cursor) {
        if (*cursor < 0x20u || *cursor == '"' || *cursor == '\\' || *cursor >= 0x7Fu) {
            return false;
        }
    }
    return true;
}

size_t aln_header_write(char *out, size_t cap, const struct aln_header *header) {
    if (out == nullptr || header == nullptr || cap == 0u) {
        return 0;
    }
    if (header->media_type == nullptr || header->producer == nullptr ||
        header->schema_b64 == nullptr) {
        return 0;
    }
    if (!plain_text(header->media_type) || !plain_text(header->producer) ||
        !plain_text(header->schema_b64)) {
        return 0;
    }
    if ((header->codec != nullptr && !plain_text(header->codec)) ||
        (header->segment != nullptr && !plain_text(header->segment))) {
        return 0;
    }
    size_t used = 0;
    const size_t limit = cap - 1u;

#define ALN_EMIT(...)                                                                       \
    do {                                                                                    \
        const int written = snprintf(out + used, limit - used + 1u, __VA_ARGS__);            \
        if (written < 0 || (size_t)written > limit - used) {                                 \
            out[0] = '\0';                                                                  \
            return 0;                                                                       \
        }                                                                                   \
        used += (size_t)written;                                                            \
    } while (0)

    ALN_EMIT("{");
    bool first = true;
    if (header->has_chunk) {
        if (header->chunk_id == nullptr || strlen(header->chunk_id) != 32u) {
            return 0;
        }
        ALN_EMIT("\"chunk\":{\"id\":\"%s\",\"index\":%llu,\"last\":%s}", header->chunk_id,
                 (unsigned long long)header->chunk_index, header->chunk_last ? "true" : "false");
        first = false;
    }
    if (header->codec != nullptr) {
        ALN_EMIT("%s\"codec\":\"%s\"", first ? "" : ",", header->codec);
        first = false;
    }
    ALN_EMIT("%s\"media_type\":\"%s\"", first ? "" : ",", header->media_type);
    ALN_EMIT(",\"ncols\":%llu", (unsigned long long)header->ncols);
    ALN_EMIT(",\"producer\":\"%s\"", header->producer);
    ALN_EMIT(",\"schema\":\"%s\"", header->schema_b64);
    if (header->segment != nullptr) {
        ALN_EMIT(",\"segment\":\"%s\"", header->segment);
    }
    if (header->codec != nullptr) {
        if (header->zstd_level < 1 || header->zstd_level > 19) {
            return 0;
        }
        ALN_EMIT(",\"zstd_level\":%d", header->zstd_level);
    }
    ALN_EMIT("}");
#undef ALN_EMIT
    out[used] = '\0';
    return used;
}
