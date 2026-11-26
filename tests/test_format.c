#include "test.h"

#include "aln.h"

#include <locale.h>
#include <stdlib.h>
#include <string.h>

void test_format_fixed_values(void) {
    char out[64];
    CHECK(aln_format_double(out, sizeof out, 0.0) > 0);
    CHECK(strcmp(out, "0.0") == 0);
    CHECK(aln_format_double(out, sizeof out, 1.0 / 3.0) > 0);
    CHECK(strcmp(out, "0.3333333333333333") == 0);
    CHECK(aln_format_double(out, sizeof out, 2.0 / 3.0) > 0);
    CHECK(strcmp(out, "0.6666666666666666") == 0);
}

void test_format_corpus(void) {
    /* Each line is 16 hex digits of the IEEE bit pattern, one space, then the
     * exact text the reference writes. */
    FILE *file = fopen("tests/fixtures/float_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[256];
    char out[64];
    int mismatches = 0;
    int lines = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        if (length < 18u || line[16] != ' ') {
            continue;
        }
        ++lines;
        const uint64_t bits = strtoull(line, nullptr, 16);
        double value = 0.0;
        memcpy(&value, &bits, sizeof value);
        const char *expected = line + 17;
        if (aln_format_double(out, sizeof out, value) == 0 || strcmp(out, expected) != 0) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(lines == 4499);
    CHECK(mismatches == 0);
}

void test_format_ignores_host_locale(void) {
    const char *chosen = setlocale(LC_NUMERIC, "de_DE.UTF-8");
    if (chosen == nullptr) {
        printf("note: de_DE.UTF-8 absent, locale case skipped\n");
        return;
    }
    char out[64];
    CHECK(aln_format_double(out, sizeof out, 1.0 / 3.0) == 18);
    CHECK(strcmp(out, "0.3333333333333333") == 0);
    CHECK(aln_format_double(out, sizeof out, 1500.0) > 0);
    CHECK(strcmp(out, "1500.0") == 0);
    setlocale(LC_NUMERIC, "C");
}
