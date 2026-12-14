#ifndef PB_STDLIB_H
#define PB_STDLIB_H
#include <stddef.h>
void *malloc(size_t n);
void free(void *p);
void *aligned_alloc(size_t align, size_t n);
int abs(int x);
#endif
