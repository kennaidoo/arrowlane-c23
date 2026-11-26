/* Bounded model check harness. Not part of the shipped binary. */
#include "aln.h"

#include <stddef.h>

uint8_t nondet_uint8(void);
size_t nondet_size(void);

void check_prefix(void) {
    uint8_t wire[64];
    for (size_t index = 0; index < sizeof wire; ++index) {
        wire[index] = nondet_uint8();
    }
    const size_t len = nondet_size();
    __CPROVER_assume(len <= sizeof wire);

    struct aln_frame frame = {0};
    size_t header_offset = 0;
    const enum aln_status status = aln_prefix_read(wire, len, &frame, &header_offset);
    __CPROVER_assert(status == ALN_OK || status == ALN_ERR_INVALID ||
                         status == ALN_ERR_TRUNCATED || status == ALN_ERR_BAD_MAGIC ||
                         status == ALN_ERR_BAD_VERSION || status == ALN_ERR_UNKNOWN_LANE ||
                         status == ALN_ERR_OVERSIZE,
                     "prefix returns a typed status");
    if (status == ALN_OK) {
        __CPROVER_assert(header_offset == ALN_PREFIX_BYTES, "header starts after prefix");
        __CPROVER_assert((size_t)(frame.header - wire) + frame.header_len <= len,
                         "header lies inside the buffer");
        __CPROVER_assert(frame.payload_len <= ALN_MAX_PAYLOAD_BYTES, "payload capped");
        __CPROVER_assert(frame.uncompressed_len <= ALN_MAX_UNCOMPRESSED_BYTES,
                         "uncompressed capped");
    }
}

void check_tokenizer(void) {
    char text[17];
    for (size_t index = 0; index < sizeof text - 1u; ++index) {
        text[index] = (char)nondet_uint8();
    }
    text[sizeof text - 1u] = '\0';

    struct aln_json it = {.p = text, .end = text + sizeof text - 1u, .depth = 0};
    for (int step = 0; step < 8; ++step) {
        enum aln_json_kind kind = ALN_JSON_END;
        const char *raw = nullptr;
        size_t len = 0;
        double number = 0.0;
        const enum aln_status status = aln_json_next(&it, &kind, &raw, &len, &number);
        __CPROVER_assert(status == ALN_OK || status == ALN_ERR_BAD_HEADER ||
                             status == ALN_ERR_TRUNCATED,
                         "tokenizer returns a typed status");
        if (status != ALN_OK) {
            break;
        }
        __CPROVER_assert(it.p <= it.end, "cursor stays inside the buffer");
        if (kind == ALN_JSON_STRING) {
            __CPROVER_assert(raw >= text && raw + len <= it.end, "token inside buffer");
        }
    }
}
