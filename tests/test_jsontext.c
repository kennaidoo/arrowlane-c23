#include "test.h"

#include "aln.h"

#include <stdlib.h>

void test_json_string_escapes(void) {
    char out[64];
    CHECK(aln_json_string(out, sizeof out, "a\"b\\c", 5) == 9);
    CHECK(strcmp(out, "\"a\\\"b\\\\c\"") == 0);
    CHECK(aln_json_string(out, sizeof out, "\n\t", 2) == 6);
    CHECK(strcmp(out, "\"\\n\\t\"") == 0);
}

void test_json_string_control_and_nul(void) {
    char out[64];
    const char kRaw[] = {'a', '\x01', '\0', 'b'};
    CHECK(aln_json_string(out, sizeof out, kRaw, sizeof kRaw) == 16);
    CHECK(strcmp(out, "\"a\\u0001\\u0000b\"") == 0);
}

void test_json_string_utf8_passes_through(void) {
    char out[64];
    CHECK(aln_json_string(out, sizeof out, "caf\xC3\xA9", 5) == 7);
    CHECK(strcmp(out, "\"caf\xC3\xA9\"") == 0);
}

void test_json_string_corpus(void) {
    /* Each line is the hex of the raw bytes, one space, then the exact literal
     * the reference writes. An empty hex field means an empty input. */
    FILE *file = fopen("tests/fixtures/string_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[2048];
    unsigned char raw[1024];
    char out[4096];
    int mismatches = 0;
    int lines = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        const char *space = strchr(line, ' ');
        if (space == nullptr) {
            continue;
        }
        ++lines;
        const size_t hex_len = (size_t)(space - line);
        if (hex_len % 2u != 0u || hex_len / 2u > sizeof raw) {
            ++mismatches;
            continue;
        }
        size_t raw_len = 0;
        for (size_t index = 0; index < hex_len; index += 2u) {
            const char pair[3] = {line[index], line[index + 1u], '\0'};
            raw[raw_len++] = (unsigned char)strtoul(pair, nullptr, 16);
        }
        if (aln_json_string(out, sizeof out, (const char *)raw, raw_len) == 0 ||
            strcmp(out, space + 1) != 0) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(lines == 20);
    CHECK(mismatches == 0);
}
