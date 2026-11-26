#include "test.h"

#include "aln.h"

void test_json_lane_golden_3_rows(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_buf out = {0};
    CHECK(aln_json_encode(&fixture.table, &out) == ALN_OK);
    CHECK(out.len == sizeof kPayload);
    CHECK_BYTES(out.data, kPayload, sizeof kPayload);
    aln_buf_free(&out);
    aln_fixture_free(&fixture);
}

void test_json_lane_line_count(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(500, &fixture) == ALN_OK);
    struct aln_buf out = {0};
    CHECK(aln_json_encode(&fixture.table, &out) == ALN_OK);
    size_t lines = 0;
    for (size_t index = 0; index < out.len; ++index) {
        lines += out.data[index] == '\n';
    }
    CHECK(lines == 499);
    CHECK(out.len > 1000u);
    aln_buf_free(&out);
    aln_fixture_free(&fixture);
}

void test_pow10_table(void) {
    uint64_t expected = 1;
    for (unsigned power = 0; power < 20u; ++power) {
        CHECK(aln_pow10(power) == expected);
        if (power < 19u) {
            expected *= 10u;
        }
    }
    CHECK(aln_pow10(20) == 0);
}
