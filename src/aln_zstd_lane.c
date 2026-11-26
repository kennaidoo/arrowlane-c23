#include "aln.h"

#include <stdlib.h>
#include <zstd.h>
#include <zstd_errors.h>

enum aln_status aln_zstd_encode(const uint8_t *src, size_t len, int level,
                                struct aln_buf *out) {
    if (out == nullptr || (src == nullptr && len != 0u)) {
        return ALN_ERR_INVALID;
    }
    if (level < 1 || level > 19) {
        return ALN_ERR_INVALID;
    }
    const size_t bound = ZSTD_compressBound(len);
    if (bound == 0u) {
        return ALN_ERR_ZSTD;
    }
    uint8_t *dst = malloc(bound);
    if (dst == nullptr) {
        return ALN_ERR_NOMEM;
    }
    const size_t written = ZSTD_compress(dst, bound, src, len, level);
    if (ZSTD_isError(written)) {
        free(dst);
        return ALN_ERR_ZSTD;
    }
    const enum aln_status status = aln_buf_append(out, dst, written);
    free(dst);
    return status;
}

enum aln_status aln_zstd_decode(const uint8_t *src, size_t len, size_t cap,
                                struct aln_buf *out) {
    if (src == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (cap > ALN_MAX_UNCOMPRESSED_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    uint8_t *dst = malloc(cap > 0u ? cap : 1u);
    if (dst == nullptr) {
        return ALN_ERR_NOMEM;
    }
    const size_t written = ZSTD_decompress(dst, cap, src, len);
    if (ZSTD_isError(written)) {
        const enum aln_status status =
            ZSTD_getErrorCode(written) == ZSTD_error_dstSize_tooSmall ? ALN_ERR_OVERSIZE
                                                                     : ALN_ERR_ZSTD;
        free(dst);
        return status;
    }
    aln_buf_free(out);
    out->data = dst;
    out->len = written;
    out->cap = cap;
    return ALN_OK;
}
