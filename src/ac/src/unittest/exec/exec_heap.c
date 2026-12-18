/*
 * exec_heap.c - exercise m68krun's fake AllocVec/FreeVec (canary heap).
 *
 * Linked with exec_support.s (emu_AllocVec).  A clean allocate/free and
 * a deliberate one-byte overrun of a small block: the overrun must be
 * caught by the emulator (exit 3), so m68k_exec.py runs only the clean
 * path here; the overrun is a manual check (see Host/README.md).
 */
typedef unsigned long ULONG;

void *emu_AllocVec(ULONG size, ULONG flags);
void emu_FreeVec(void *p);
ULONG emu_AvailMem(ULONG flags);

#define MEMF_CLEAR 0x00010000UL

long
t_heap(long x, long y)
{
    unsigned char *p;
    unsigned char *q;
    long h;
    ULONG a0, a1;
    int i;

    (void) y;
    a0 = emu_AvailMem(0);
    p = (unsigned char *) emu_AllocVec(32, MEMF_CLEAR);
    q = (unsigned char *) emu_AllocVec(8, 0);
    if (p == 0 || q == 0)
        return -1;
    for (i = 0; i < 32; i++)
        if (p[i] != 0)
            return -2;
    for (i = 0; i < 8; i++)
        q[i] = (unsigned char) (x + i);
    h = 0;
    for (i = 0; i < 8; i++)
        h = h * 31 + q[i];
    emu_FreeVec(q);
    emu_FreeVec(p);
    a1 = emu_AvailMem(0);
    /* freed blocks merge and the top one goes back: all memory returns */
    if (a1 != a0)
        return -3;
    return h;
}
