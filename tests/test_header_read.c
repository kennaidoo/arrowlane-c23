#include "test.h"

#include "aln.h"

void test_header_read_golden(void) {
    static const char kHeader[] =
        "{\"media_type\":\"application/x-ndjson\",\"ncols\":8,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    struct aln_header_reader reader = {0};
    CHECK(aln_header_read(kHeader, strlen(kHeader), &reader) == ALN_OK);
    CHECK(reader.ncols == 8);
    CHECK(reader.schema_len == 4);
    CHECK(memcmp(reader.schema, "QUJD", 4) == 0);
    CHECK(strcmp(reader.media_type, "application/x-ndjson") == 0);
    CHECK(!reader.has_chunk);
}

void test_header_read_chunk_and_unknown_keys(void) {
    static const char kHeader[] =
        "{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"index\":2,\"last\":true},"
        "\"extra\":{\"deep\":[1,2,{\"x\":null}]},"
        "\"media_type\":\"application/x-ndjson\",\"ncols\":3,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    struct aln_header_reader reader = {0};
    CHECK(aln_header_read(kHeader, strlen(kHeader), &reader) == ALN_OK);
    CHECK(reader.has_chunk);
    CHECK(reader.chunk_index == 2);
    CHECK(reader.chunk_last == true);
    CHECK(strcmp(reader.chunk_id, "0123456789abcdef0123456789abcdef") == 0);
}

void test_header_read_rejects(void) {
    struct aln_header_reader reader = {0};
    static const char kOpen[] = "[]";
    static const char kNoSchema[] = "{\"ncols\":8}";
    static const char kTruncated[] = "{\"schema\":\"QQ==\",";
    static const char kShortId[] =
        "{\"chunk\":{\"id\":\"short\",\"index\":0,\"last\":true},"
        "\"ncols\":1,\"schema\":\"QQ==\"}";
    static const char kDuplicate[] = "{\"ncols\":1,\"ncols\":2,\"schema\":\"QQ==\"}";
    CHECK(aln_header_read(kOpen, strlen(kOpen), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kNoSchema, strlen(kNoSchema), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kTruncated, strlen(kTruncated), &reader) == ALN_ERR_TRUNCATED);
    CHECK(aln_header_read(kShortId, strlen(kShortId), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kDuplicate, strlen(kDuplicate), &reader) == ALN_ERR_BAD_HEADER);
}
