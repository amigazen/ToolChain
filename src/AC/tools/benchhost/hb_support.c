/*
 * hb_support.c - the C library and harness functions the Benchwork
 * kernels need, for running them on m68krun (no AmigaOS).  Memory comes
 * from a bump heap; output is dropped.  The string/memory routines are
 * plain C, so the memcpy-var / memmove rows measure AC compiling these,
 * not cclib.
 */
#include <stddef.h>

typedef unsigned long ULONG;
typedef unsigned char UBYTE;

static UBYTE *heap = (UBYTE *) 0x00400000L;     /* up to the stack */

ULONG checksum(ULONG seed, const void *data, ULONG len)
{
    const UBYTE *p = (const UBYTE *) data;
    ULONG h = seed ? seed : 2166136261UL;

    while (len--)
        h = (h ^ *p++) * 16777619UL;
    return h;
}

void *bench_alloc(ULONG size, const char *what)
{
    void *p;

    (void) what;
    p = heap;
    heap += (size + 7) & ~7UL;
    return p;
}

void bench_free(void *p) { (void) p; }
void bench_dbg(const char *msg) { (void) msg; }
void bench_dbg_num(const char *msg, unsigned long v) { (void) msg; (void) v; }
void *malloc(size_t n) { return bench_alloc(n, 0); }
void free(void *p) { (void) p; }

void *memcpy(void *d, const void *s, size_t n)
{
    UBYTE *dp = d;
    const UBYTE *sp = s;

    while (n--)
        *dp++ = *sp++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    UBYTE *dp = d;
    const UBYTE *sp = s;

    if (dp <= sp) {
        while (n--)
            *dp++ = *sp++;
    }
    else {
        dp += n;
        sp += n;
        while (n--)
            *--dp = *--sp;
    }
    return d;
}

void *memset(void *d, int c, size_t n)
{
    UBYTE *dp = d;

    while (n--)
        *dp++ = (UBYTE) c;
    return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const UBYTE *p = a, *q = b;

    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p - *q;
    return 0;
}

char *strcpy(char *d, const char *s)
{
    char *r = d;

    while ((*d++ = *s++) != 0)
        ;
    return r;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (UBYTE) *a - (UBYTE) *b;
}

size_t strlen(const char *s)
{
    const char *p = s;

    while (*p)
        p++;
    return p - s;
}

void *stderr;
int printf(const char *f, ...) { (void) f; return 0; }
int fputs(const char *s, void *f) { (void) s; (void) f; return 0; }
int fputc(int c, void *f) { (void) f; return c; }
int putc(int c, void *f) { (void) f; return c; }
int vfprintf(void *f, const char *s, void *ap) { (void) f; (void) s; (void) ap; return 0; }
char _ctype[256];
