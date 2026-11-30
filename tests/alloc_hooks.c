#include <stddef.h>
#include <stdlib.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void __real_free(void *pointer);

static long g_limit = -1;
static long g_live = 0;
static long g_calls = 0;

void alloc_fail_after(long calls) {
    g_limit = calls;
    g_calls = 0;
}

long alloc_live(void) {
    return g_live;
}

long alloc_calls(void) {
    return g_calls;
}

static int should_fail(void) {
    if (g_limit < 0) {
        return 0;
    }
    if (g_calls++ == g_limit) {
        return 1;
    }
    return 0;
}

void *__wrap_malloc(size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *pointer = __real_malloc(size);
    if (pointer != NULL) {
        ++g_live;
    }
    return pointer;
}

void *__wrap_calloc(size_t count, size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *pointer = __real_calloc(count, size);
    if (pointer != NULL) {
        ++g_live;
    }
    return pointer;
}

void *__wrap_realloc(void *pointer, size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *next = __real_realloc(pointer, size);
    if (next != NULL && pointer == NULL) {
        ++g_live;
    }
    return next;
}

void __wrap_free(void *pointer) {
    if (pointer != NULL) {
        --g_live;
    }
    __real_free(pointer);
}
