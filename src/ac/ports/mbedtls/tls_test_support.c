/*
 * tls_test_support.c - platform functions for tls_client_test.c on m68krun.
 *
 * The string and formatting functions come from AmiTLS's
 * mbedtls_port/atls_mbedtls_libc.c (the code amitls.library links), so the
 * test exercises them too.  Memory goes through m68krun's fake
 * AllocVec/FreeVec (emu_AllocVec in exec_support.s) with canary guards.
 * Host time via m68krun-hostnet.library; seeded xorshift entropy (tests
 * only: not secure).
 */
#include <stddef.h>
#include <string.h>
#include <time.h>

#include <mbedtls/platform.h>
#include <mbedtls/platform_time.h>

struct Library;
extern struct Library *HostNetBase;
long hn_time(void);
#pragma libcall HostNetBase hn_time 36 00

typedef unsigned long ULONG;

#define MEMF_CLEAR 0x00010000UL

void *emu_AllocVec(ULONG size, ULONG flags);
void emu_FreeVec(void *p);

void *
malloc(size_t n)
{
    if (n == 0)
        return NULL;
    return emu_AllocVec((ULONG) n, 0);
}

void *
calloc(size_t n, size_t m)
{
    size_t k;

    if (n == 0 || m == 0)
        return NULL;
    if (n > (size_t) 0xFFFFFFFFUL / m)
        return NULL;
    k = n * m;
    return emu_AllocVec((ULONG) k, MEMF_CLEAR);
}

void
free(void *v)
{
    if (v != NULL)
        emu_FreeVec(v);
}

time_t
time(time_t *t)
{
    time_t now;

    now = (time_t) hn_time();
    if (t != NULL)
        *t = now;
    return now;
}

mbedtls_ms_time_t
mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t) hn_time() * 1000;
}

int
mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags,
                             size_t *estimate_bits, unsigned char *output,
                             size_t output_size)
{
    static ULONG x = 0;
    size_t i;

    (void) flags;
    if (x == 0)
        x = (ULONG) hn_time() | 1;
    for (i = 0; i < output_size; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        output[i] = (unsigned char) (x >> 7);
    }
    *estimate_bits = output_size * 8;
    return 0;
}
