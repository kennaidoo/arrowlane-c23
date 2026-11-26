#include "test.h"

#include "aln.h"

void test_buf_append_and_grow(void) {
    struct aln_buf buf = {0};
    CHECK(aln_buf_append(&buf, "abc", 3) == ALN_OK);
    CHECK(buf.len == 3);
    CHECK(aln_buf_append(&buf, "def", 3) == ALN_OK);
    CHECK(buf.len == 6);
    CHECK(memcmp(buf.data, "abcdef", 6) == 0);
    CHECK(aln_buf_append_zeros(&buf, 4) == ALN_OK);
    CHECK(buf.len == 10);
    CHECK(buf.data[9] == 0);
    aln_buf_free(&buf);
    CHECK(buf.data == nullptr);
    CHECK(buf.len == 0);
    aln_buf_free(&buf);
}

void test_buf_rejects_overflow(void) {
    struct aln_buf buf = {0};
    buf.len = 2; /* a lying length is enough to make the sum overflow */
    CHECK(aln_buf_reserve(&buf, SIZE_MAX - 1u) == ALN_ERR_OVERSIZE);
    CHECK(aln_buf_append(&buf, nullptr, 1) == ALN_ERR_INVALID);
    aln_buf_free(&buf);
}

void test_status_text(void) {
    CHECK(strcmp(aln_status_text(ALN_OK), "ok") == 0);
    CHECK(strcmp(aln_status_text(ALN_ERR_CHECKSUM), "checksum mismatch") == 0);
    CHECK(strcmp(aln_status_text(ALN_ERR_UNSUPPORTED), "unsupported") == 0);
}
