#include "test.h"

#include "aln.h"

void test_prefix_golden(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    const struct aln_frame frame = {
        .lane = ALN_LANE_JSON,
        .flags = 0,
        .rows = 3,
        .payload_len = 606,
        .uncompressed_len = 606,
        .crc = 0xCA8AB4F0u,
        .header_len = 728,
    };
    unsigned char out[ALN_PREFIX_BYTES];
    aln_prefix_write(out, &frame);
    CHECK_BYTES(out, kFrame, ALN_PREFIX_BYTES);
}
