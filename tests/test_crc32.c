#include "test.h"

#include "aln.h"

void test_crc32_known_vector(void) {
    CHECK(aln_crc32((const unsigned char *)"123456789", 9) == 0xCBF43926u);
    CHECK(aln_crc32(nullptr, 0) == 0u);
}

void test_crc32_golden_payload(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    CHECK(aln_crc32(kPayload, sizeof kPayload) == 0xCA8AB4F0u);
}

/* The slice-by-8 tables are built at first call from the polynomial. This is the
 * bitwise definition they must equal, so the table cannot drift. */
static uint32_t bitwise_crc(const unsigned char *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t index = 0; index < len; ++index) {
        crc ^= data[index];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void test_crc_bitwise_matches(void) {
    unsigned char buffer[64];
    for (unsigned value = 0; value < 256u; ++value) {
        buffer[0] = (unsigned char)value;
        CHECK(aln_crc32(buffer, 1) == bitwise_crc(buffer, 1));
    }
    uint32_t state = 0x1234u;
    for (int round = 0; round < 1000; ++round) {
        const size_t length = (size_t)(state % sizeof buffer);
        for (size_t index = 0; index < length; ++index) {
            state = state * 1103515245u + 12345u;
            buffer[index] = (unsigned char)(state >> 16);
        }
        CHECK(aln_crc32(buffer, length) == bitwise_crc(buffer, length));
    }
}
