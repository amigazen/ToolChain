/*
 * stdlib.h - AC standard C header (ac.lib by default, cclib with -cclib).
 */
#ifndef STDLIB_H
#define STDLIB_H 1

#include <stddef.h>

#ifndef __DIV_T
#define __DIV_T 1
typedef struct { int quot; int rem; } div_t;
#endif
#ifndef __LDIV_T
#define __LDIV_T 1
typedef struct { long quot; long rem; } ldiv_t;
#endif
#ifndef __LLDIV_T
#define __LLDIV_T 1
typedef struct { long long quot; long long rem; } lldiv_t;
#endif

#define EXIT_SUCCESS    0
#define EXIT_FAILURE    20      /* AmigaDOS RETURN_FAIL */
#define RAND_MAX        32767
#define MB_CUR_MAX      1

#ifdef __CCLIB__
#ifndef PROTO_CCLIB_H
/* cclib's LVO prototypes give div/ldiv a result pointer (SAS/C libcall
 * cannot return structs).  Hide those and declare the ISO forms: the
 * SAS/C struct-return convention (hidden pointer pushed last) is exactly
 * the LVO's stack layout, so crt/ac_lvos.s binds them. */
#define div  __cclib_lvo_div
#define ldiv __cclib_lvo_ldiv
#include <proto/cclib.h>
#undef div
#undef ldiv
#endif
div_t div(int n, int d);
ldiv_t ldiv(long n, long d);
void exit(int status);
void abort(void);
int atexit(void (*func)(void));
#else
void *malloc(size_t n);
void *calloc(size_t n, size_t size);
void *realloc(void *p, size_t n);
void free(void *p);
void exit(int status);
void _Exit(int status);
void abort(void);
int atexit(void (*func)(void));
char *getenv(const char *name);
int system(const char *cmd);
int atoi(const char *s);
long atol(const char *s);
long long atoll(const char *s);
double atof(const char *s);
long strtol(const char *s, char **end, int base);
unsigned long strtoul(const char *s, char **end, int base);
long long strtoll(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
double strtod(const char *s, char **end);
float strtof(const char *s, char **end);
void qsort(void *base, size_t n, size_t size,
           int (*cmp)(const void *, const void *));
void *bsearch(const void *key, const void *base, size_t n, size_t size,
              int (*cmp)(const void *, const void *));
int abs(int j);
long labs(long j);
long long llabs(long long j);
div_t div(int n, int d);
ldiv_t ldiv(long n, long d);
lldiv_t lldiv(long long n, long long d);
int rand(void);
void srand(unsigned int seed);
int mblen(const char *s, size_t n);
int mbtowc(wchar_t *pwc, const char *s, size_t n);
int wctomb(char *s, wchar_t wc);
size_t mbstowcs(wchar_t *pwcs, const char *s, size_t n);
size_t wcstombs(char *s, const wchar_t *pwcs, size_t n);

#if defined(__AC__) && !defined(AC_NO_BUILTINS)
int __builtin_abs(int j);
long __builtin_labs(long j);
#define abs(j)      __builtin_abs(j)
#define labs(j)     __builtin_labs(j)
#endif
#endif /* __CCLIB__ */

#endif /* STDLIB_H */
