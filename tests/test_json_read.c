#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t file_digest(const char *path, int index) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        return 0;
    }
    char line[128];
    int at = 0;
    uint32_t value = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        if (at == index) {
            char *tab = strchr(line, '\t');
            if (tab != nullptr) {
                value = (uint32_t)strtoul(tab + 1, nullptr, 16);
            }
            break;
        }
        ++at;
    }
    fclose(file);
    return value;
}

void test_json_round_trip_digests(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_buf payload = {0};
    CHECK(aln_json_encode(&fixture.table, &payload) == ALN_OK);

    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_owned_table decoded = {0};
    CHECK(aln_json_decode(&schema, payload.data, payload.len, &decoded) == ALN_OK);
    CHECK(decoded.table.rows == 3);
    CHECK(decoded.table.ncols == 8);
    for (int index = 0; index < 8; ++index) {
        CHECK(aln_column_digest(&decoded.table.cols[index], 3) ==
              file_digest("tests/fixtures/digests_3.txt", index));
    }
    aln_owned_table_free(&decoded);
    aln_schema_free(&schema);
    aln_buf_free(&payload);
    aln_fixture_free(&fixture);
}

void test_json_decode_rejects(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_owned_table decoded = {0};
    static const char kBad[] = "{\"id\":0}\n";
    CHECK(aln_json_decode(&schema, (const uint8_t *)kBad, strlen(kBad), &decoded) ==
          ALN_ERR_BAD_HEADER);
    static const char kNotJson[] = "not json\n";
    CHECK(aln_json_decode(&schema, (const uint8_t *)kNotJson, strlen(kNotJson), &decoded) ==
          ALN_ERR_BAD_HEADER);
    aln_schema_free(&schema);
}

static enum aln_status decode_day(const struct aln_schema *schema, const char *date) {
    char row[512];
    snprintf(row, sizeof row,
             "{\"id\":0,\"name\":null,\"score\":0.0,\"ok\":true,"
             "\"day\":{\"$\":\"date\",\"v\":\"%s\"},"
             "\"amount\":{\"$\":\"dec\",\"v\":\"12.34\"},"
             "\"ts\":{\"$\":\"ts\",\"v\":\"2026-10-28T12:00:00+00:00\"},"
             "\"blob\":{\"$\":\"bin\",\"v\":\"AAEC\"}}\n",
             date);
    struct aln_owned_table decoded = {0};
    const enum aln_status status =
        aln_json_decode(schema, (const uint8_t *)row, strlen(row), &decoded);
    aln_owned_table_free(&decoded);
    return status;
}

void test_json_decode_date_validation(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    CHECK(decode_day(&schema, "2026-01-01") == ALN_OK);
    CHECK(decode_day(&schema, "2024-02-29") == ALN_OK);
    CHECK(decode_day(&schema, "2026-02-29") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-02-30") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-13-01") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-00-10") == ALN_ERR_BAD_HEADER);
    aln_schema_free(&schema);
}
