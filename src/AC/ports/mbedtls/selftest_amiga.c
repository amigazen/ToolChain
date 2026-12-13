/*
 * selftest_amiga.c - run the Mbed TLS self-tests on a real Amiga.
 *
 * Built and linked by ports/mbedtls/selftest-amiga (AmigaDOS script)
 * against the AC-built mbedtls.lib, the AC C runtime and cclib.library.
 * Prints each test's own output (verbose) and a summary; the return code
 * is 0 when every test passes, 20 otherwise.
 *
 * The two platform hooks below are for TESTING ONLY.  The entropy is a
 * pseudo-random stream seeded from the video beam position and a CIA
 * timer: it is NOT cryptographically secure and must never be used for
 * real keys.  A real Amiga platform layer (timer.device / hardware noise,
 * bsdsocket) replaces this file for actual TLS use.
 */
#include <stdio.h>
#include <stddef.h>

extern int mbedtls_aes_self_test(int verbose);
extern int mbedtls_ccm_self_test(int verbose);
extern int mbedtls_ctr_drbg_self_test(int verbose);
extern int mbedtls_entropy_self_test(int verbose);
extern int mbedtls_entropy_source_self_test(int verbose);
extern int mbedtls_sha256_self_test(int verbose);

/* VHPOSR (beam position) and CIA-A timer A low byte */
#define VHPOSR      (*(volatile unsigned short *) 0xDFF006L)
#define CIAA_TALO   (*(volatile unsigned char *) 0xBFE401L)

static unsigned long seed_state = 0;

static unsigned long
next_word(void)
{
    unsigned long   x;

    if (seed_state == 0)
        seed_state = 2463534242UL ^ ((unsigned long) VHPOSR << 8)
                     ^ (unsigned long) CIAA_TALO;
    x = seed_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    x ^= (unsigned long) VHPOSR;   /* keep stirring in beam timing */
    seed_state = x;
    return x;
}

/*
 * MBEDTLS_PSA_DRIVER_GET_ENTROPY hook (mbedtls/platform.h).  TEST ONLY:
 * claims full entropy so the self-tests run; not secure.
 */
int
mbedtls_platform_get_entropy(unsigned long flags, size_t *estimate_bits,
                             unsigned char *output, size_t output_size)
{
    size_t          i;

    (void) flags;
    for (i = 0; i < output_size; i++)
        output[i] = (unsigned char) next_word();
    *estimate_bits = output_size * 8;
    return 0;
}

/* MBEDTLS_PLATFORM_MS_TIME_ALT hook.  TEST ONLY: a counter, not a clock. */
long long
mbedtls_ms_time(void)
{
    static long long ms = 0;

    return ms += 10;
}

struct test {
    const char     *name;
    int           (*fn)(int);
};

static const struct test tests[] = {
    { "aes",            mbedtls_aes_self_test },
    { "ccm",            mbedtls_ccm_self_test },
    { "ctr_drbg",       mbedtls_ctr_drbg_self_test },
    { "entropy",        mbedtls_entropy_self_test },
    { "entropy_source", mbedtls_entropy_source_self_test },
    { "sha256",         mbedtls_sha256_self_test },
};

int
main(void)
{
    int             i, n, failed, rc;

    n = (int) (sizeof(tests) / sizeof(tests[0]));
    failed = 0;
    printf("Mbed TLS self-tests (AC build)\n\n");
    for (i = 0; i < n; i++) {
        printf("== %s\n", tests[i].name);
        rc = tests[i].fn(1);
        if (rc != 0) {
            failed++;
            printf("== %s FAILED (returned %d)\n\n", tests[i].name, rc);
        }
        else
            printf("== %s passed\n\n", tests[i].name);
    }
    printf("%d of %d self-tests passed\n", n - failed, n);
    return failed ? 20 : 0;
}
