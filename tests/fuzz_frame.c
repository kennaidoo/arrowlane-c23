#include "aln.h"

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    (void)aln_frame_read(data, size, &frame, &header_offset);
    return 0;
}
