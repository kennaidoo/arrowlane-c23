#include "test.h"

#include "aln.h"

void test_schema_write_round_trip(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_buf message = {0};
    CHECK(aln_schema_encode(&schema, &message) == ALN_OK);
    CHECK(message.len >= 8u);
    CHECK(message.data[0] == 0xFFu);
    const uint32_t metadata_len = (uint32_t)message.data[4] |
                                  ((uint32_t)message.data[5] << 8) |
                                  ((uint32_t)message.data[6] << 16) |
                                  ((uint32_t)message.data[7] << 24);
    CHECK(metadata_len == message.len - 8u);
    CHECK(metadata_len % 8u == 0u);

    struct aln_schema decoded = {0};
    CHECK(aln_schema_decode(message.data, message.len, &decoded) == ALN_OK);
    CHECK(decoded.ncols == schema.ncols);
    for (int64_t index = 0; index < schema.ncols; ++index) {
        CHECK(strcmp(decoded.fields[index].name, schema.fields[index].name) == 0);
        CHECK(decoded.fields[index].type == schema.fields[index].type);
    }
    aln_schema_free(&decoded);
    aln_buf_free(&message);
    aln_schema_free(&schema);
}

void test_schema_write_rejects(void) {
    struct aln_schema schema = {0};
    struct aln_buf message = {0};
    CHECK(aln_schema_encode(&schema, &message) == ALN_ERR_INVALID);
}
