#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <stdlib.h>

static void check_digest_file(const char *path, int64_t rows) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(rows, &fixture) == ALN_OK);
    CHECK(fixture.table.rows == rows);
    CHECK(fixture.table.ncols == 8);

    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        aln_fixture_free(&fixture);
        return;
    }
    char line[128];
    int columns = 0;
    int mismatches = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        line[strcspn(line, "\r\n")] = '\0';
        char *tab = strchr(line, '\t');
        if (tab == nullptr) {
            continue;
        }
        *tab = '\0';
        const uint32_t expected = (uint32_t)strtoul(tab + 1, nullptr, 16);
        const uint32_t actual = aln_column_digest(&fixture.cols[columns], rows);
        if (actual != expected) {
            printf("column %s: c digest %08x, file %08x\n", line, actual, expected);
            ++mismatches;
        }
        ++columns;
    }
    fclose(file);
    CHECK(columns == 8);
    CHECK(mismatches == 0);
    aln_fixture_free(&fixture);
}

void test_fixture_digests_3(void) { check_digest_file("tests/fixtures/digests_3.txt", 3); }
void test_fixture_digests_500(void) { check_digest_file("tests/fixtures/digests_500.txt", 500); }

void test_date_helpers(void) {
    CHECK(aln_days_from_civil(1970, 1, 1) == 0);
    CHECK(aln_days_from_civil(2026, 1, 1) == 20454);
    CHECK(aln_micros_from_civil(2026, 10, 28, 12, 0, 0) == 1793188800000000ll);
}

void test_month_table(void) {
    for (int year = 2000; year <= 2400; ++year) {
        const unsigned leap =
            ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) ? 1u : 0u;
        unsigned expected = 0;
        for (unsigned month = 1; month <= 12u; ++month) {
            CHECK(aln_month_start(leap, month) == expected);
            const unsigned days = aln_days_in_month(year, month);
            CHECK(days >= 28u && days <= 31u);
            expected += days;
        }
        CHECK(expected == (leap != 0u ? 366u : 365u));
    }
    CHECK(aln_month_start(1u, 2u) == 31u);
    CHECK(aln_days_in_month(2024, 2u) == 29u);
    CHECK(aln_days_in_month(2026, 2u) == 28u);
    CHECK(aln_days_in_month(1900, 2u) == 28u);
    CHECK(aln_days_in_month(2000, 2u) == 29u);
}
