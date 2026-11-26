#include "test.h"

#include "aln.h"

void test_zstd_round_trip(void) {
    struct aln_buf raw = {0};
    CHECK(aln_buf_append(&raw, "arrowlane", 9) == ALN_OK);
    struct aln_buf packed = {0};
    CHECK(aln_zstd_encode(raw.data, raw.len, 3, &packed) == ALN_OK);
    CHECK(packed.len > 0u);

    struct aln_buf back = {0};
    CHECK(aln_zstd_decode(packed.data, packed.len, raw.len, &back) == ALN_OK);
    CHECK(back.len == raw.len);
    CHECK_BYTES(back.data, raw.data, raw.len);

    struct aln_buf too_small = {0};
    CHECK(aln_zstd_decode(packed.data, packed.len, raw.len - 1u, &too_small) ==
          ALN_ERR_OVERSIZE);
    CHECK(too_small.data == nullptr);

    CHECK(aln_zstd_encode(raw.data, raw.len, 0, &packed) == ALN_ERR_INVALID);
    CHECK(aln_zstd_encode(raw.data, raw.len, 20, &packed) == ALN_ERR_INVALID);
    aln_buf_free(&back);
    aln_buf_free(&packed);
    aln_buf_free(&raw);
}

void test_zstd_rejects_junk(void) {
    const uint8_t junk[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    struct aln_buf out = {0};
    CHECK(aln_zstd_decode(junk, sizeof junk, 1024, &out) == ALN_ERR_ZSTD);
    CHECK(out.data == nullptr);
}

void test_pack_zstd_round_trip(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_buf raw = {0};
    CHECK(aln_ipc_encode(&fixture.table, &schema, &raw) == ALN_OK);

    struct aln_buf frame = {0};
    CHECK(aln_pack(&fixture.table, ALN_LANE_IPC_ZSTD, 3, &frame) == ALN_OK);
    struct aln_frame read = {0};
    size_t header_offset = 0;
    CHECK(aln_frame_read(frame.data, frame.len, &read, &header_offset) == ALN_OK);
    CHECK(read.lane == ALN_LANE_IPC_ZSTD);
    CHECK(read.uncompressed_len == raw.len);

    struct aln_buf back = {0};
    CHECK(aln_zstd_decode(read.payload, (size_t)read.payload_len,
                          (size_t)read.uncompressed_len, &back) == ALN_OK);
    CHECK(back.len == raw.len);
    CHECK_BYTES(back.data, raw.data, raw.len);

    aln_buf_free(&back);
    aln_buf_free(&frame);
    aln_buf_free(&raw);
    aln_schema_free(&schema);
    aln_fixture_free(&fixture);
}
