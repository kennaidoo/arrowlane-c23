#include "test.h"

#include "aln.h"

static struct aln_frame make_frame(void) {
    return (struct aln_frame){
        .lane = ALN_LANE_IPC,
        .flags = 0,
        .rows = 3,
        .payload_len = 606,
        .uncompressed_len = 606,
        .crc = 0xCA8AB4F0u,
        .header_len = 728,
    };
}

void test_prefix_read_ok(void) {
    struct aln_frame written = make_frame();
    uint8_t wire[ALN_PREFIX_BYTES + 728u] = {0};
    aln_prefix_write(wire, &written);
    struct aln_frame read = {0};
    size_t header_offset = 0;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_OK);
    CHECK(header_offset == ALN_PREFIX_BYTES);
    CHECK(read.lane == ALN_LANE_IPC);
    CHECK(read.payload_len == 606);
    CHECK(read.crc == 0xCA8AB4F0u);
}

void test_prefix_read_rejects(void) {
    struct aln_frame written = make_frame();
    uint8_t wire[ALN_PREFIX_BYTES];
    struct aln_frame read = {0};
    size_t header_offset = 0;

    aln_prefix_write(wire, &written);
    wire[0] = 'X';
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_BAD_MAGIC);

    aln_prefix_write(wire, &written);
    wire[4] = 2;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_BAD_VERSION);

    aln_prefix_write(wire, &written);
    wire[5] = 9;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_UNKNOWN_LANE);

    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, 37, &read, &header_offset) == ALN_ERR_TRUNCATED);

    written.payload_len = ALN_MAX_PAYLOAD_BYTES + 1u;
    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_OVERSIZE);

    written.payload_len = 606;
    written.uncompressed_len = ALN_MAX_UNCOMPRESSED_BYTES + 1u;
    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_OVERSIZE);
}
