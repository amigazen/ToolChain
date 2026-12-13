/*
 * emu_support.c - the C library and platform hooks Mbed TLS needs when
 * its self-tests run on m68krun (scripts/mbedtls_selftest.py): no
 * AmigaOS, so memory comes from a bump heap and output is dropped (the
 * tests run with verbose 0 and report through their return value).
 *
 * memcpy, memset, exit and atexit come from the exec test support
 * (src/unittest/exec/exec_support.s), which m68k_exec.crt_objects() adds.
 *
 * The entropy hook is deterministic: fine for known-answer tests, never
 * for real use.  On the Amiga, amiga_platform.c supplies the real hooks.
 */
#include <stddef.h>
#include <string.h>

typedef unsigned long ULONG;
typedef unsigned char UBYTE;

static UBYTE *heap = (UBYTE *) 0x00400000L;     /* grows up to the stack */

void *malloc(size_t n)
{
    ULONG *p;

    /* size word ahead of the block, kept 8-byte aligned */
    p = (ULONG *) heap;
    heap += ((n + 7) & ~7UL) + 8;
    p[0] = (ULONG) n;
    return p + 2;
}

void *calloc(size_t n, size_t m)
{
    void *p;
    size_t k;

    k = n * m;
    p = malloc(k);
    memset(p, 0, k);    /* one long fill, as AllocVec(MEMF_CLEAR) */
    return p;
}

void free(void *p) { (void) p; }

/*
 * -DEMU_AMITLS_LIBC: AmiTLS's mbedtls_port/atls_mbedtls_libc.c supplies the
 * string and formatting functions instead (mbedtls_selftest.py
 * --amitls-libc; configurations that format X.509 names need snprintf).
 */
#ifndef EMU_AMITLS_LIBC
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

int memcmp(const void *a, const void *b, size_t n)
{
    const UBYTE *p = a, *q = b;

    for (; n > 0; n--, p++, q++)
        if (*p != *q)
            return *p < *q ? -1 : 1;
    return 0;
}

size_t strlen(const char *s)
{
    const char *p = s;

    while (*p)
        p++;
    return (size_t) (p - s);
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char) *a - (unsigned char) *b;
}
#endif /* EMU_AMITLS_LIBC */

int printf(const char *fmt, ...) { (void) fmt; return 0; }
int puts(const char *s) { (void) s; return 0; }
int putchar(int c) { return c; }

long time(long *t)
{
    if (t)
        *t = 0;
    return 0;
}

/* MBEDTLS_PLATFORM_MS_TIME_ALT */
long long mbedtls_ms_time(void)
{
    static long long ms = 0;

    return ms += 10;
}

/*
 * MBEDTLS_PSA_DRIVER_GET_ENTROPY: an xorshift stream, the same every run.
 * Signature from mbedtls/platform.h:
 *   int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags,
 *                                    size_t *estimate_bits,
 *                                    unsigned char *output, size_t output_size);
 */
int mbedtls_platform_get_entropy(unsigned long flags, size_t *estimate_bits,
                                 unsigned char *output, size_t output_size)
{
    static ULONG x = 2463534242UL;
    size_t i;

    (void) flags;
    for (i = 0; i < output_size; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        output[i] = (unsigned char) x;
    }
    *estimate_bits = output_size * 8;
    return 0;
}

/* rsa.c's self-test random generator */
int rand(void)
{
    static ULONG r = 12345;

    r = r * 1103515245UL + 12345UL;
    return (int) ((r >> 16) & 0x7FFF);
}

/* assert() failure (AC's assert.h): stop the emulator */
void _Assert(char *what)
{
    (void) what;
    for (;;)
        ;
}
