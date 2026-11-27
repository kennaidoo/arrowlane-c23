#include "test.h"

#include <stdarg.h>
#include <stdio.h>

int aln_test_checks = 0;
int aln_test_failures = 0;

void aln_test_fail(const char *file, int line, const char *expr) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
}

void aln_test_failf(const char *file, int line, const char *format, ...) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: ", file, line);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void test_smoke(void);
void test_crc32_known_vector(void);
void test_crc32_golden_payload(void);
void test_crc_bitwise_matches(void);
void test_base64_vectors(void);
void test_base64_round_trip(void);
void test_base64_alphabet(void);
void test_format_fixed_values(void);
void test_format_corpus(void);
void test_format_ignores_host_locale(void);
void test_json_string_escapes(void);
void test_json_string_control_and_nul(void);
void test_json_string_utf8_passes_through(void);
void test_json_string_corpus(void);
void test_buf_append_and_grow(void);
void test_buf_rejects_overflow(void);
void test_status_text(void);
void test_prefix_golden(void);
void test_prefix_read_ok(void);
void test_prefix_read_rejects(void);
void test_header_golden(void);
void test_header_chunk_is_first(void);
void test_header_zstd_and_segment_order(void);
void test_header_rejects_oversize(void);
void test_json_tokens(void);
void test_json_unescape(void);
void test_header_read_golden(void);
void test_header_read_chunk_and_unknown_keys(void);
void test_header_read_rejects(void);
void test_frame_golden_byte_identical(void);
void test_frame_read_parts(void);
void test_frame_read_rejects_trailing_and_short(void);
void test_fixture_digests_3(void);
void test_fixture_digests_500(void);
void test_date_helpers(void);
void test_month_table(void);
void test_json_lane_golden_3_rows(void);
void test_json_lane_line_count(void);
void test_pow10_table(void);
void test_schema_decode_golden(void);
void test_schema_decode_rejects(void);
void test_schema_write_round_trip(void);
void test_schema_write_rejects(void);
void test_json_round_trip_digests(void);
void test_json_decode_rejects(void);
void test_json_decode_date_validation(void);
void test_ipc_write_framing(void);
void test_ipc_read_golden(void);
void test_zstd_round_trip(void);
void test_zstd_rejects_junk(void);
void test_pack_zstd_round_trip(void);
void test_shm_round_trip(void);
void test_shm_rejects(void);
void test_shm_sweep(void);
void test_shm_two_process(void);
void test_select_known_cases(void);
void test_cost_model_digest(void);
void test_chunks_round_trip(void);
void test_chunks_reject_mixed_id(void);
void test_property_crc_affine(void);
void test_property_base64_inverse(void);
void test_property_float_round_trip(void);
void test_property_escape_inverse(void);
void test_property_table_round_trip(void);
void test_property_selector(void);
void test_fuzz_mutations(void);
void test_differential_reject_484(void);
void test_differential_reject_620(void);
void test_differential_reject_636(void);

struct test_case {
    const char *name;
    void (*run)(void);
};

static const struct test_case kCases[] = {
    {"smoke", test_smoke},
    {"crc32 known vector", test_crc32_known_vector},
    {"crc32 golden payload", test_crc32_golden_payload},
    {"crc bitwise matches", test_crc_bitwise_matches},
    {"base64 vectors", test_base64_vectors},
    {"base64 round trip", test_base64_round_trip},
    {"base64 alphabet", test_base64_alphabet},
    {"format fixed values", test_format_fixed_values},
    {"format corpus", test_format_corpus},
    {"format ignores host locale", test_format_ignores_host_locale},
    {"json string escapes", test_json_string_escapes},
    {"json string control and nul", test_json_string_control_and_nul},
    {"json string utf8 passes through", test_json_string_utf8_passes_through},
    {"json string corpus", test_json_string_corpus},
    {"buffer append and grow", test_buf_append_and_grow},
    {"buffer rejects overflow", test_buf_rejects_overflow},
    {"status text", test_status_text},
    {"prefix golden", test_prefix_golden},
    {"prefix read ok", test_prefix_read_ok},
    {"prefix read rejects", test_prefix_read_rejects},
    {"header golden", test_header_golden},
    {"header chunk is first", test_header_chunk_is_first},
    {"header zstd and segment order", test_header_zstd_and_segment_order},
    {"header rejects oversize", test_header_rejects_oversize},
    {"json tokens", test_json_tokens},
    {"json unescape", test_json_unescape},
    {"header read golden", test_header_read_golden},
    {"header read chunk and unknown keys", test_header_read_chunk_and_unknown_keys},
    {"header read rejects", test_header_read_rejects},
    {"frame golden byte identical", test_frame_golden_byte_identical},
    {"frame read parts", test_frame_read_parts},
    {"frame read rejects trailing and short", test_frame_read_rejects_trailing_and_short},
    {"fixture digests 3", test_fixture_digests_3},
    {"fixture digests 500", test_fixture_digests_500},
    {"date helpers", test_date_helpers},
    {"month table", test_month_table},
    {"json lane golden 3 rows", test_json_lane_golden_3_rows},
    {"json lane line count", test_json_lane_line_count},
    {"pow10 table", test_pow10_table},
    {"schema decode golden", test_schema_decode_golden},
    {"schema decode rejects", test_schema_decode_rejects},
    {"schema write round trip", test_schema_write_round_trip},
    {"schema write rejects", test_schema_write_rejects},
    {"json round trip digests", test_json_round_trip_digests},
    {"json decode rejects", test_json_decode_rejects},
    {"json decode date validation", test_json_decode_date_validation},
    {"ipc write framing", test_ipc_write_framing},
    {"ipc read golden", test_ipc_read_golden},
    {"zstd round trip", test_zstd_round_trip},
    {"zstd rejects junk", test_zstd_rejects_junk},
    {"pack zstd round trip", test_pack_zstd_round_trip},
    {"shm round trip", test_shm_round_trip},
    {"shm rejects", test_shm_rejects},
    {"shm sweep", test_shm_sweep},
    {"shm two process", test_shm_two_process},
    {"select known cases", test_select_known_cases},
    {"cost model digest", test_cost_model_digest},
    {"chunks round trip", test_chunks_round_trip},
    {"chunks reject mixed id", test_chunks_reject_mixed_id},
    {"property crc affine", test_property_crc_affine},
    {"property base64 inverse", test_property_base64_inverse},
    {"property float round trip", test_property_float_round_trip},
    {"property escape inverse", test_property_escape_inverse},
    {"property table round trip", test_property_table_round_trip},
    {"property selector", test_property_selector},
    {"fuzz mutations", test_fuzz_mutations},
    {"differential reject 484", test_differential_reject_484},
    {"differential reject 620", test_differential_reject_620},
    {"differential reject 636", test_differential_reject_636},
};

int main(void) {
    const size_t count = sizeof kCases / sizeof kCases[0];
    for (size_t index = 0; index < count; ++index) {
        const int before = aln_test_failures;
        kCases[index].run();
        printf("%s %zu - %s\n", aln_test_failures == before ? "ok" : "not ok", index + 1,
               kCases[index].name);
    }
    printf("RESULT: %s checks=%d failures=%d\n", aln_test_failures == 0 ? "PASS" : "FAIL",
           aln_test_checks, aln_test_failures);
    return aln_test_failures == 0 ? 0 : 1;
}
