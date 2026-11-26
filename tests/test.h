#ifndef ALN_TEST_H
#define ALN_TEST_H

#include <stdio.h>
#include <string.h>

extern int aln_test_checks;
extern int aln_test_failures;

void aln_test_fail(const char *file, int line, const char *expr);
void aln_test_failf(const char *file, int line, const char *format, ...);

#define CHECK(condition)                                                                   \
    do {                                                                                   \
        ++aln_test_checks;                                                                 \
        if (!(condition)) {                                                                \
            aln_test_fail(__FILE__, __LINE__, #condition);                                 \
        }                                                                                  \
    } while (0)

#define CHECK_BYTES(left, right, count)                                                    \
    do {                                                                                   \
        ++aln_test_checks;                                                                 \
        if (memcmp((left), (right), (count)) != 0) {                                       \
            aln_test_fail(__FILE__, __LINE__, "bytes differ: " #left " vs " #right);       \
        }                                                                                  \
    } while (0)

#endif /* ALN_TEST_H */
