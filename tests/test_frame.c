#include "test.h"

#include "aln.h"

#include <stdio.h>

static void load(const char *path, unsigned char *out, size_t cap, size_t *len) {
    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        *len = 0;
        return;
    }
    *len = fread(out, 1, cap, file);
    fclose(file);
}

void test_frame_golden_byte_identical(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char schema_b64[1024];
    size_t schema_b64_len = 0;
    load("tests/fixtures/golden3.schema", schema_b64, sizeof schema_b64 - 1u, &schema_b64_len);
    schema_b64[schema_b64_len] = '\0';

    struct aln_buf out = {0};
    CHECK(aln_frame_write(&out, ALN_LANE_JSON, 0, 3, 8, 606, kPayload, sizeof kPayload,
                          (const char *)schema_b64, nullptr) == ALN_OK);
    CHECK(out.len == sizeof kFrame);
    CHECK_BYTES(out.data, kFrame, sizeof kFrame);
    aln_buf_free(&out);
}

void test_frame_read_parts(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    CHECK(aln_frame_read(kFrame, sizeof kFrame, &frame, &header_offset) == ALN_OK);
    CHECK(header_offset == ALN_PREFIX_BYTES);
    CHECK(frame.payload_len == 606);
    CHECK(frame.crc == 0xCA8AB4F0u);
    CHECK(memcmp(frame.payload, "\x7b", 1) == 0);
}

void test_frame_read_rejects_trailing_and_short(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char copy[4096];
    memcpy(copy, kFrame, sizeof kFrame);
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_OK);
    copy[37] ^= 0xFFu;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_ERR_TRUNCATED);
    memcpy(copy, kFrame, sizeof kFrame);
    copy[header_offset + frame.header_len + 10u] ^= 0x01u;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_ERR_CHECKSUM);
    CHECK(aln_frame_read(copy, sizeof kFrame - 1u, &frame, &header_offset) ==
          ALN_ERR_TRUNCATED);
}
