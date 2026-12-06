#include "aln.h"
#include "aln_internal.h"

#include <locale.h>
#include <pthread.h>
#include <stdckdint.h>
#include <stdlib.h>
#include <string.h>

static locale_t g_c_locale;
static pthread_once_t g_locale_once = PTHREAD_ONCE_INIT;

static void create_c_locale(void) {
    g_c_locale = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
}

locale_t aln_c_locale(void) {
    (void)pthread_once(&g_locale_once, create_c_locale);
    return g_c_locale;
}

const char *aln_status_text(enum aln_status status) {
    switch (status) {
    case ALN_OK: return "ok";
    case ALN_ERR_INVALID: return "invalid argument";
    case ALN_ERR_NOMEM: return "out of memory";
    case ALN_ERR_BUFFER_SMALL: return "buffer too small";
    case ALN_ERR_BAD_MAGIC: return "bad magic";
    case ALN_ERR_BAD_VERSION: return "unsupported version";
    case ALN_ERR_UNKNOWN_LANE: return "unknown lane";
    case ALN_ERR_TRUNCATED: return "truncated frame";
    case ALN_ERR_OVERSIZE: return "oversize frame";
    case ALN_ERR_CHECKSUM: return "checksum mismatch";
    case ALN_ERR_BAD_HEADER: return "bad header";
    case ALN_ERR_SCHEMA: return "bad schema";
    case ALN_ERR_IPC: return "bad IPC stream";
    case ALN_ERR_ZSTD: return "zstd error";
    case ALN_ERR_SHM: return "segment error";
    case ALN_ERR_AUTH: return "token mismatch";
    case ALN_ERR_UNSUPPORTED: return "unsupported";
    case ALN_ERR_IO: return "io error";
    }
    return "unknown status";
}

enum aln_status aln_buf_reserve(struct aln_buf *buf, size_t extra) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    size_t need = 0;
    if (ckd_add(&need, buf->len, extra)) {
        return ALN_ERR_OVERSIZE;
    }
    if (need <= buf->cap) {
        return ALN_OK;
    }
    size_t cap = (buf->cap == 0u) ? 256u : buf->cap;
    while (cap < need) {
        size_t grown = 0;
        if (ckd_add(&grown, cap, cap / 2u + 1u)) {
            cap = need;
            break;
        }
        cap = grown;
    }
    uint8_t *next = (uint8_t *)realloc(buf->data, cap);
    if (next == nullptr) {
        return ALN_ERR_NOMEM;
    }
    buf->data = next;
    buf->cap = cap;
    return ALN_OK;
}

enum aln_status aln_buf_append(struct aln_buf *buf, const void *src, size_t len) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (len == 0u) {
        return ALN_OK;
    }
    if (src == nullptr) {
        return ALN_ERR_INVALID;
    }
    const enum aln_status status = aln_buf_reserve(buf, len);
    if (status != ALN_OK) {
        return status;
    }
    memcpy(buf->data + buf->len, src, len);
    buf->len += len;
    return ALN_OK;
}

enum aln_status aln_buf_append_zeros(struct aln_buf *buf, size_t len) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    const size_t start = buf->len;
    const enum aln_status status = aln_buf_reserve(buf, len);
    if (status != ALN_OK) {
        return status;
    }
    memset(buf->data + start, 0, len);
    buf->len += len;
    return ALN_OK;
}

void aln_buf_free(struct aln_buf *buf) {
    if (buf == nullptr) {
        return;
    }
    free(buf->data);
    buf->data = nullptr;
    buf->len = 0;
    buf->cap = 0;
}
