/* constant operands of && and ||: the dead side must go, the live one stay */
#include <stdio.h>
static int n;
extern void never(void);        /* AC must not reference it */
#ifdef __GNUC__
void never(void) { }
#endif
static int hit(int r) { n = n * 3 + 1 + r; return r; }
static int val(long long big, double d, int x)
{
    int r = 0;
    if (0 && x) never();
    if (0 && x & 1) { never(); }
    if (0 && x && x > 1) never();
    if (1 || hit(1)) r += 1; else never();
    if (hit(x) && 0) r += 2;
    if (hit(x) || 1) r += 4;
    if (1 && hit(x)) r += 8;
    if (0 || hit(x)) r += 16;
    if (1 && big) r += 32;
    if (0 || d) r += 64;
    if (!(0 && hit(1))) r += 128;
    r += (1 && big) * 256 + (0 || d) * 512 + (1 && x) * 1024 + (x && 0) * 2048 + (x || 1) * 4096;
    r += (0 && hit(1)) + 2 * (1 || hit(1));
    r += (0 && hit(1) ? 3 : 5) << 16;
    while (0 && hit(2)) never();
    do n++; while (0 && hit(2));
    if (0x100000000LL && x) r ^= 1;
    if (0LL || x) r ^= 2;
    for (; 1 && x < 5; x++) r += 3;
    return r;
}
int main(void)
{
    int r;
    r = val(0, 0.0, 0); printf("%d %d\n", r, n);
    r = val(0x100000000LL, 0.5, 2); printf("%d %d\n", r, n);
    r = val(-1, -1.0, 256); printf("%d %d\n", r, n);
    return 0;
}
