#include "test.h"

#include "aln.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t g_state = 0x9E3779B97F4A7C15u;

static uint64_t next_random(void) {
    g_state += 0x9E3779B97F4A7C15u;
    uint64_t z = g_state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

void test_property_crc_affine(void) {
    /* CRC-32 is affine over GF(2): for equal length a and b,
     * crc(a xor b) = crc(a) xor crc(b) xor crc(0). */
    unsigned char left[256];
    unsigned char right[256];
    unsigned char mixed[256];
    unsigned char zeros[256] = {0};
    for (int round = 0; round < 1000; ++round) {
        const size_t length = (size_t)(next_random() % (sizeof left + 1u));
        for (size_t index = 0; index < length; ++index) {
            left[index] = (unsigned char)next_random();
            right[index] = (unsigned char)next_random();
            mixed[index] = (unsigned char)(left[index] ^ right[index]);
        }
        /* The affine constant depends on the message length, so crc(0) must be
         * taken over the same length. */
        const uint32_t zero_crc = aln_crc32(zeros, length);
        const uint32_t expected =
            aln_crc32(left, length) ^ aln_crc32(right, length) ^ zero_crc;
        if (aln_crc32(mixed, length) != expected) {
            CHECK(0);
            return;
        }
    }
    ++aln_test_checks;
}

void test_property_base64_inverse(void) {
    unsigned char raw[256];
    char text[512];
    unsigned char back[256];
    for (size_t length = 0; length <= sizeof raw; ++length) {
        for (size_t index = 0; index < length; ++index) {
            raw[index] = (unsigned char)next_random();
        }
        const size_t text_len = aln_base64_encode(raw, length, text, sizeof text);
        const size_t expected_len = ((length + 2u) / 3u) * 4u;
        CHECK(text_len == expected_len);
        const size_t back_len = aln_base64_decode(text, text_len, back, sizeof back);
        CHECK(back_len == length);
        CHECK_BYTES(back, raw, length);
    }
}

void test_property_float_round_trip(void) {
    FILE *file = fopen("tests/fixtures/float_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[256];
    int mismatches = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        if (length < 18u || line[16] != ' ') {
            continue;
        }
        const uint64_t bits = strtoull(line, nullptr, 16);
        double value = 0.0;
        memcpy(&value, &bits, sizeof value);
        char out[64];
        if (aln_format_double(out, sizeof out, value) == 0) {
            ++mismatches;
            continue;
        }
        const double parsed = strtod(out, nullptr);
        uint64_t back = 0;
        memcpy(&back, &parsed, sizeof back);
        if (back != bits) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(mismatches == 0);
}

void test_property_escape_inverse(void) {
    char escaped[4096];
    char plain[1024];
    for (int round = 0; round < 1000; ++round) {
        unsigned char raw[64];
        const size_t length = (size_t)(next_random() % sizeof raw);
        for (size_t index = 0; index < length; ++index) {
            raw[index] = (unsigned char)next_random();
        }
        const size_t escaped_len =
            aln_json_string(escaped, sizeof escaped, (const char *)raw, length);
        CHECK(escaped_len >= 2u);
        if (escaped_len < 2u) {
            continue;
        }
        size_t plain_len = 0;
        CHECK(aln_json_unescape(escaped + 1, escaped_len - 2u, plain, sizeof plain,
                                &plain_len) == ALN_OK);
        CHECK(plain_len == length);
        CHECK_BYTES(plain, raw, length);
    }
}

void test_property_table_round_trip(void) {
    static const int64_t kShapes[] = {0, 1, 2, 7, 64, 1000};
    for (size_t shape = 0; shape < sizeof kShapes / sizeof kShapes[0]; ++shape) {
        const int64_t rows = kShapes[shape];
        struct aln_fixture fixture = {0};
        CHECK(aln_fixture_build(rows, &fixture) == ALN_OK);
        struct aln_buf payload = {0};
        CHECK(aln_json_encode(&fixture.table, &payload) == ALN_OK);
        struct aln_schema schema = {0};
        CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
        struct aln_owned_table decoded = {0};
        CHECK(aln_json_decode(&schema, payload.data, payload.len, &decoded) == ALN_OK);
        CHECK(decoded.table.rows == rows);
        for (int64_t column = 0; column < fixture.table.ncols; ++column) {
            CHECK(aln_column_digest(&fixture.table.cols[column], rows) ==
                  aln_column_digest(&decoded.table.cols[column], rows));
        }
        aln_owned_table_free(&decoded);
        aln_schema_free(&schema);
        aln_buf_free(&payload);
        aln_fixture_free(&fixture);
    }
}

void test_property_selector(void) {
    /* For the latency policy a bigger table never predicts less time on the
     * same lane, and the same input gives the same decision twice. */
    for (int axis = 0; axis < 3; ++axis) {
        const enum aln_topology topology = (enum aln_topology)axis;
        for (int lane = 1; lane <= 4; ++lane) {
            double previous = -1.0;
            for (int sample = 1; sample <= 200; ++sample) {
                const uint64_t bytes = (uint64_t)sample * 10000u;
                const double value = aln_predict_ms((enum aln_lane)lane, bytes, topology,
                                                    ALN_POLICY_LATENCY);
                if (value < previous) {
                    CHECK(0);
                }
                previous = value;
            }
        }
        for (int sample = 1; sample <= 200; ++sample) {
            const uint64_t bytes = (uint64_t)sample * 10000u;
            struct aln_decision first = {0};
            struct aln_decision second = {0};
            CHECK(aln_select(1000, bytes, topology, ALN_POLICY_LATENCY, nullptr, false,
                             &first) == ALN_OK);
            CHECK(aln_select(1000, bytes, topology, ALN_POLICY_LATENCY, nullptr, false,
                             &second) == ALN_OK);
            CHECK(first.lane == second.lane);
            CHECK(strcmp(first.reason, second.reason) == 0);
        }
    }
}
