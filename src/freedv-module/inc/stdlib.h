#pragma once
#include <stddef.h>
void *malloc(size_t); void *calloc(size_t,size_t); void free(void *); void *realloc(void*,size_t);
void abort(void); int abs(int); void exit(int);
#define RAND_MAX 0x7fff
int rand(void); void srand(unsigned); int atoi(const char*); long labs(long);
