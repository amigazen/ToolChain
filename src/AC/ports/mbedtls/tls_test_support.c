/*
 * tls_test_support.c - platform functions for tls_client_test.c on m68krun.
 *
 * The string and formatting functions come from AmiTLS's
 * mbedtls_port/atls_mbedtls_libc.c (the code amitls.library links), so the
 * test exercises them too.  Here: a size-class heap that reuses freed
 * blocks (a TLS handshake allocates and frees many bignums), host time via
 * m68krun-hostnet.library, and a seeded xorshift entropy source (tests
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

/* blocks of 16 << k bytes, k = 0..19; header holds k */
#define NCLASS 20
static void *freelist[NCLASS];
static unsigned char *heap = (unsigned char *) 0x00400000L;

void *
malloc(size_t n)
{
    ULONG *p;
    int k;

    if (n == 0)
        return NULL;
    for (k = 0; k < NCLASS && ((ULONG) 16 << k) < n + 4; k++)
        ;
    if (k == NCLASS)
        return NULL;
    if (freelist[k] != NULL) {
        p = (ULONG *) freelist[k];
        freelist[k] = *(void **) (p + 1);
    } else {
        p = (ULONG *) heap;
        heap += (ULONG) 16 << k;
        if ((ULONG) heap >= 0x00E00000UL)
            return NULL;
        p[0] = (ULONG) k;
    }
    return p + 1;
}

void *
calloc(size_t n, size_t m)
{
    void *p;

    if (m != 0 && n > 0xFFFFFFFFUL / m)
        return NULL;
    /* cleared in one memset, as AllocVec(MEMF_CLEAR) does in amitls.library,
     * so profiles of the handshake are not dominated by this loop */
    p = malloc(n * m);
    if (p != NULL)
        memset(p, 0, n * m);
    return p;
}

void
free(void *v)
{
    ULONG *p;

    if (v == NULL)
        return;
    p = (ULONG *) v - 1;
    *(void **) (p + 1) = freelist[p[0]];
    freelist[p[0]] = p;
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
