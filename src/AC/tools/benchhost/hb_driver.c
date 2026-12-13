/*
 * hb_driver.c - entry points for scripts/bench_host.py: m68krun calls
 * hb_setup(i) once, then hb_run(i) for each timed iteration (cycles).
 */
#include "bench.h"

static const struct bench *const B[] = {
    &bench_dhry, &bench_backdrop, &bench_lha_pack, &bench_lha_unpack,
    &bench_memcpy_small, &bench_memcpy_large, &bench_memcpy_var_small,
    &bench_memcpy_var_large, &bench_memmove_small, &bench_memmove_large,
    &bench_wipeout_tris
};

long hb_setup(long i) { return B[i]->setup() ? 1 : 0; }

long hb_run(long i)
{
    ULONG c;

    c = 0;
    if (!B[i]->run(&c))
        return 0xdead0000L;
    return (long) c;
}

extern UBYTE *corpus_alloc(void);
ULONG checksum(ULONG seed, const void *data, ULONG len);

/* debugging aids: checksum of the generated corpus */
long hb_corpus(void) { return (long) checksum(0, corpus_alloc(), 256UL * 1024); }
