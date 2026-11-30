#include "test.h"

#include <stdarg.h>
#include <stdio.h>

int aln_test_checks = 0;
int aln_test_failures = 0;

void aln_test_fail(const char *file, int line, const char *expr) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
}

void aln_test_failf(const char *file, int line, const char *format, ...) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: ", file, line);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void test_alloc_failures_schema(void);
void test_alloc_failures_json(void);
void test_alloc_failures_frame(void);
void test_alloc_failures_ipc(void);
void test_alloc_failures_pack(void);

int main(void) {
    static const struct test_case {
        const char *name;
        void (*run)(void);
    } kCases[] = {
        {"allocation failures schema", test_alloc_failures_schema},
        {"allocation failures json", test_alloc_failures_json},
        {"allocation failures frame", test_alloc_failures_frame},
        {"allocation failures ipc", test_alloc_failures_ipc},
        {"allocation failures pack", test_alloc_failures_pack},
    };
    const size_t count = sizeof kCases / sizeof kCases[0];
    for (size_t index = 0; index < count; ++index) {
        const int before = aln_test_failures;
        kCases[index].run();
        printf("%s %zu - %s\n", aln_test_failures == before ? "ok" : "not ok", index + 1,
               kCases[index].name);
    }
    printf("RESULT: %s checks=%d failures=%d\n", aln_test_failures == 0 ? "PASS" : "FAIL",
           aln_test_checks, aln_test_failures);
    return aln_test_failures == 0 ? 0 : 1;
}
