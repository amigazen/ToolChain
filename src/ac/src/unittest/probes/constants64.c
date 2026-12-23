/* 64-bit constant arithmetic in initialisers */
#include <stdio.h>
#define MX 9223372036854775807LL
static long long a[] = { (MX - 1) / 1000000, MX % 1000, -MX / 7, -MX % 7,
    (-MX - 1) / 2, 5LL / -3, 5LL % -3, -5LL % 3, 1000000000000LL / 1000000 };
static unsigned long long u[] = { 18446744073709551615ULL / 10, 18446744073709551615ULL % 10,
    18446744073709551615ULL / 18446744073709551614ULL, 1ULL << 40 };
static double d[] = { (MX - 1) / 1000000, -(MX / 4096), 18446744073709551615ULL / 3 };
static int n[(int)(1000000000000LL / 250000000000LL)];
int main(void)
{
    int i;
    for (i = 0; i < 9; i++) printf("%08lx%08lx\n", (unsigned long)(a[i] >> 32) & 0xffffffffUL, (unsigned long)a[i] & 0xffffffffUL);
    for (i = 0; i < 4; i++) printf("%08lx%08lx\n", (unsigned long)(u[i] >> 32), (unsigned long)u[i] & 0xffffffffUL);
    for (i = 0; i < 3; i++) printf("%.0f\n", d[i] / 1048576.0);
    printf("%d\n", (int)(sizeof n / sizeof n[0]));
    return 0;
}
