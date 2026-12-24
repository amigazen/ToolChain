/* amiga_exec.c - runs the generated call table and checks every result.
   Kinds: 0 no result, 1 D0, 2 D0:D1, 3 double within 4 ulp, 4 float
   within 4 ulp (-math=68881 keeps FPU precision, as SAS/C). */
#include <stdio.h>
#include "amiga_exec.h"

#define MAXFN 512

static int within4ulp(unsigned long gh, unsigned long gl,
                      unsigned long wh, unsigned long wl)
{
    unsigned long dh, dl;

    if (gh == wh && gl == wl)
        return 1;
    if (((gh | wh) & 0x7fffffffUL) == 0 && gl == 0 && wl == 0)
        return 1;                       /* +0 and -0 */
    if ((gh ^ wh) & 0x80000000UL)
        return 0;
    if (gh > wh || (gh == wh && gl > wl)) {
        dl = gl - wl; dh = gh - wh - (gl < wl);
    } else {
        dl = wl - gl; dh = wh - gh - (wl < gl);
    }
    return dh == 0 && dl <= 4;
}

int xrun(const char *file, const struct xfn *fns, int nfns,
         const unsigned long *const *chunks)
{
    const unsigned long *calls;
    static long nbad[MAXFN];
    static long ncall[MAXFN];
    unsigned long out[2];
    unsigned long hdr, w0, w1;
    const unsigned long *a;
    long total = 0, failing = 0, rc;
    int f, kind, n, ok, i;

    for (i = 0; i < nfns && i < MAXFN; i++)
        nbad[i] = ncall[i] = 0;
    printf("%s: %d functions\n", file, nfns);
    while ((calls = *chunks++) != 0)
    while ((hdr = *calls) != 0xffffffffUL) {
        f = (int)(hdr >> 16);
        kind = (int)(hdr >> 8) & 0xff;
        n = (int)hdr & 0xff;
        a = calls + 1;
        w0 = a[n];
        w1 = a[n + 1];
        calls = a + n + 2;
        out[0] = out[1] = 0;
        rc = ac_xcall(fns[f].fn, a, n, out);
        ok = rc == 0;
        if (ok && kind == 1)
            ok = out[0] == w0;
        else if (ok && kind == 2)
            ok = out[0] == w0 && out[1] == w1;
        else if (ok && kind == 3)
            ok = within4ulp(out[0], out[1], w0, w1);
        else if (ok && kind == 4)
            ok = out[0] == w0 || (((out[0] | w0) & 0x7fffffffUL) == 0)
                || (((out[0] ^ w0) & 0x80000000UL) == 0
                    && (out[0] > w0 ? out[0] - w0 : w0 - out[0]) <= 4);
        total++;
        ncall[f]++;
        if (!ok) {
            if (nbad[f] < 3) {
                printf("  FAIL %s(", fns[f].name);
                for (i = 0; i < n; i++)
                    printf(i ? ",%08lx" : "%08lx", a[i]);
                printf(") got %08lx:%08lx want %08lx:%08lx%s%s\n",
                       out[0], out[1], w0, w1,
                       (rc & 1) ? " regs" : "", (rc & 2) ? " sp" : "");
            }
            nbad[f]++;
        }
    }
    for (i = 0; i < nfns; i++) {
        if (nbad[i]) {
            printf("FAIL: %-16s %ld of %ld calls\n", fns[i].name, nbad[i], ncall[i]);
            failing++;
        }
    }
    printf("%s: %s: %ld calls, %ld failing functions\n",
           failing ? "FAIL" : "PASS", file, total, failing);
    return failing ? 10 : 0;
}
