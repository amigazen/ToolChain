/* amiga_exec.h - self-checking exec tests on a real Amiga (see
   scripts/amiga_exec.py).  The *_drv.c files are generated. */
#ifndef AMIGA_EXEC_H
#define AMIGA_EXEC_H

struct xfn {
    long (*fn)();
    const char *name;
};

int xrun(const char *file, const struct xfn *fns, int nfns,
         const unsigned long *const *chunks);

/* ac_xcall.s: call fn with n argument longs, store D0/D1 in out[0..1].
   Returns 0, or 1 if a callee-saved register changed, 2 if A7 moved. */
long ac_xcall(long (*fn)(), const unsigned long *args, long n,
              unsigned long *out);

#endif
