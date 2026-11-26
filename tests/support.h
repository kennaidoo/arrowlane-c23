#ifndef ALN_TEST_SUPPORT_H
#define ALN_TEST_SUPPORT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

unsigned char *aln_read_file(FILE *file, size_t *len);
uint32_t file_digest(const char *path, int index);

#endif
