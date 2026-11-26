#include "test.h"

#include "aln.h"

static uint32_t read_u32(const uint8_t *data) {
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

void test_ipc_write_framing(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_ipc_encode(&fixture.table, &schema, &stream) == ALN_OK);
    CHECK(stream.len % 8u == 0u);
    CHECK(stream.len >= 16u);

    CHECK(read_u32(stream.data) == 0xFFFFFFFFu);
    const uint32_t schema_meta = read_u32(stream.data + 4);
    CHECK(schema_meta % 8u == 0u);
    size_t at = 8u + schema_meta;
    CHECK(at + 8u <= stream.len);
    CHECK(read_u32(stream.data + at) == 0xFFFFFFFFu);
    const uint32_t batch_meta = read_u32(stream.data + at + 4);
    CHECK(batch_meta % 8u == 0u);
    at += 8u + batch_meta;
    CHECK(at <= stream.len - 8u);
    CHECK(read_u32(stream.data + stream.len - 8u) == 0xFFFFFFFFu);
    CHECK(read_u32(stream.data + stream.len - 4u) == 0u);
    aln_buf_free(&stream);
    aln_schema_free(&schema);
    aln_fixture_free(&fixture);
}
