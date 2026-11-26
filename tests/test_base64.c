#include "test.h"

#include "aln.h"

void test_base64_vectors(void) {
    char out[16];
    CHECK(aln_base64_encode((const unsigned char *)"", 0, out, sizeof out) == 0);
    CHECK(aln_base64_encode((const unsigned char *)"f", 1, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zg==") == 0);
    CHECK(aln_base64_encode((const unsigned char *)"fo", 2, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zm8=") == 0);
    CHECK(aln_base64_encode((const unsigned char *)"foo", 3, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zm9v") == 0);
}

void test_base64_round_trip(void) {
    const unsigned char kRaw[] = {0x00, 0x01, 0x02, 0xFF};
    char encoded[16];
    unsigned char decoded[8];
    const size_t encoded_len = aln_base64_encode(kRaw, sizeof kRaw, encoded, sizeof encoded);
    CHECK(encoded_len == 8);
    CHECK(strcmp(encoded, "AAEC/w==") == 0);
    CHECK(aln_base64_decode(encoded, encoded_len, decoded, sizeof decoded) == 4);
    CHECK_BYTES(decoded, kRaw, 4);
}

void test_base64_alphabet(void) {
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char raw[1];
    char out[8];
    for (unsigned value = 0; value < 256u; ++value) {
        raw[0] = (unsigned char)value;
        const size_t length = aln_base64_encode(raw, 1, out, sizeof out);
        CHECK(length == 4);
        CHECK(strchr(kAlphabet, out[0]) != nullptr);
        CHECK(strchr(kAlphabet, out[1]) != nullptr);
        CHECK(out[2] == '=');
        CHECK(out[3] == '=');
    }
}
