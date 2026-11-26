#include "aln.h"

#include <locale.h>
#include <pthread.h>

static locale_t g_c_locale;
static pthread_once_t g_locale_once = PTHREAD_ONCE_INIT;

static void create_c_locale(void) {
    g_c_locale = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
}

locale_t aln_c_locale(void) {
    (void)pthread_once(&g_locale_once, create_c_locale);
    return g_c_locale;
}
