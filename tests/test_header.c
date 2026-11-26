#include "test.h"

#include "aln.h"

void test_header_golden(void) {
    static const char kExpected[] =
        "{\"media_type\":\"application/x-ndjson\",\"ncols\":8,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    char out[256];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
    };
    const size_t written = aln_header_write(out, sizeof out, &header);
    CHECK(written == strlen(kExpected));
    CHECK(strcmp(out, kExpected) == 0);
}

void test_header_chunk_is_first(void) {
    char out[256];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
        .has_chunk = true,
        .chunk_id = "0123456789abcdef0123456789abcdef",
        .chunk_index = 2,
        .chunk_last = true,
    };
    CHECK(aln_header_write(out, sizeof out, &header) > 0);
    CHECK(strncmp(out, "{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\","
                        "\"index\":2,\"last\":true},",
                  strlen("{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\","
                         "\"index\":2,\"last\":true},")) == 0);
}

void test_header_zstd_and_segment_order(void) {
    char out[256];
    const struct aln_header zstd = {
        .media_type = "application/vnd.apache.arrow.stream",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .codec = "zstd",
        .zstd_level = 3,
    };
    CHECK(aln_header_write(out, sizeof out, &zstd) > 0);
    CHECK(strstr(out, "\"codec\":\"zstd\"") != nullptr);
    CHECK(strstr(out, "\"zstd_level\":3") != nullptr);
    CHECK(strstr(out, "\"codec\"") < strstr(out, "\"media_type\""));

    const struct aln_header shm = {
        .media_type = "application/vnd.arrowlane.shm",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
        .segment = "al-00112233445566778899aabbccddeeff",
    };
    CHECK(aln_header_write(out, sizeof out, &shm) > 0);
    CHECK(strstr(out, "\"segment\":\"al-00112233445566778899aabbccddeeff\"") != nullptr);
}

void test_header_rejects_oversize(void) {
    char out[32];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
    };
    CHECK(aln_header_write(out, sizeof out, &header) == 0);
}
