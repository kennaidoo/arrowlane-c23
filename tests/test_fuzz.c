#include "test.h"

#include "aln.h"

#include <string.h>

void test_fuzz_mutations(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char copy[4096];
    uint32_t state = 0x12345678u;
    int crashes = 0;
    (void)crashes;
    for (int iteration = 0; iteration < 20000; ++iteration) {
        memcpy(copy, kFrame, sizeof kFrame);
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const size_t at = state % sizeof kFrame;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        copy[at] ^= (unsigned char)(state >> 24);
        struct aln_frame frame = {0};
        size_t header_offset = 0;
        const enum aln_status status =
            aln_frame_read(copy, sizeof kFrame, &frame, &header_offset);
        CHECK(status == ALN_OK || status == ALN_ERR_CHECKSUM ||
              status == ALN_ERR_BAD_HEADER || status == ALN_ERR_TRUNCATED ||
              status == ALN_ERR_OVERSIZE || status == ALN_ERR_UNKNOWN_LANE ||
              status == ALN_ERR_BAD_MAGIC || status == ALN_ERR_BAD_VERSION ||
              status == ALN_ERR_SCHEMA || status == ALN_ERR_UNSUPPORTED ||
              status == ALN_ERR_IPC || status == ALN_ERR_ZSTD);
    }
    ++aln_test_checks;
}
