#pragma once
#include <stddef.h>
#include <stdarg.h>
typedef struct FILE FILE; extern FILE *stderr, *stdout;
int fprintf(FILE*,const char*,...); int printf(const char*,...); int sprintf(char*,const char*,...);
int snprintf(char*,size_t,const char*,...); int fflush(FILE*); int vfprintf(FILE*,const char*,va_list);
FILE *fopen(const char*,const char*); int fclose(FILE*); size_t fread(void*,size_t,size_t,FILE*); size_t fwrite(const void*,size_t,size_t,FILE*);
