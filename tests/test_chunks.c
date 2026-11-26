#include "test.h"

#include "aln.h"

#include <string.h>

void test_chunks_round_trip(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(101, &fixture) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_chunks_pack(&fixture.table, ALN_LANE_JSON, 40, &stream) == ALN_OK);

    struct aln_chunk_reader reader = {0};
    CHECK(aln_chunks_open(stream.data, stream.len, &reader) == ALN_OK);
    CHECK(reader.chunks == 3);
    int64_t rows = 0;
    while (aln_chunks_next(&reader) == ALN_OK) {
        rows += (int64_t)reader.frame.rows;
    }
    CHECK(rows == 101);
    CHECK(reader.saw_last == true);
    aln_buf_free(&stream);
    aln_fixture_free(&fixture);
}

void test_chunks_reject_mixed_id(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(10, &fixture) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_chunks_pack(&fixture.table, ALN_LANE_JSON, 5, &stream) == ALN_OK);

    static const char kMarker[] = "\"chunk\":{\"id\":\"";
    size_t found = 0;
    int seen = 0;
    for (size_t index = 0; index + strlen(kMarker) < stream.len; ++index) {
        if (memcmp(stream.data + index, kMarker, strlen(kMarker)) == 0) {
            ++seen;
            if (seen == 2) {
                found = index + strlen(kMarker);
                break;
            }
        }
    }
    CHECK(seen == 2);
    CHECK(found > 0u);
    stream.data[found] = (stream.data[found] == '0') ? '1' : '0';

    struct aln_chunk_reader reader = {0};
    CHECK(aln_chunks_open(stream.data, stream.len, &reader) == ALN_ERR_BAD_HEADER);
    aln_buf_free(&stream);
    aln_fixture_free(&fixture);
}
