/* Declarations shared by the library translation units, kept out of the public
 * header on purpose.
 *
 * aln_c_locale returns a POSIX locale_t. That type does not exist in a strict
 * C23 translation unit without a feature test macro, so publishing it forced
 * every consumer to compile with -D_POSIX_C_SOURCE. Measured: a plain
 * `gcc -std=c23 -Iinclude` on a file including aln.h failed with
 * "unknown type name 'locale_t'" before this split, and compiled after it.
 */
#ifndef ALN_INTERNAL_H
#define ALN_INTERNAL_H

#include "aln.h"

#include <locale.h>

ALN_NODISCARD locale_t aln_c_locale(void);

#endif
