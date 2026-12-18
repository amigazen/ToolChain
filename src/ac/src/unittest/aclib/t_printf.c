/* ac.lib test: printf family.  Output must match the host C library. */
#include <stdio.h>
#include <string.h>

/*
 * ac.lib's %f/%e/%g are exact to 17 significant digits: values whose
 * %f needs more (1e100) or that sit just off a decimal tie (0.15) may
 * differ from a C library with exact conversion, so they are not here.
 */
static const double dv[] = {
    0.0, 1.0, -1.0, 0.5, 0.1, 1.5, 2.5, 3.14159265358979, -2.71828182845905,
    100.0, 123456.789, 1e10, 1.25e-5, 9.999999, 99.5, 0.000123456,
    1.602e-19, 4.9e-300, 999999.5, 0.05, 0.25, 0.375, 1234567.0, -0.0,
    0.125, 1e16
};
static const double big[] = { 6.02214076e23, 1e100, 1.7976931348623157e308, 2.2250738585072014e-308 };

int main(void)
{
    char buf[64];
    int i, n;
    long long ll = -1234567890123LL;
    unsigned long long ull = 18446744073709551615ULL;

    printf("[%d] [%5d] [%-5d] [%05d] [%+d] [% d] [%.3d] [%8.3d]\n", 42, 42, 42, 42, 42, 42, 7, -7);
    printf("[%i] [%u] [%x] [%X] [%#x] [%o] [%#o] [%#X]\n", -5, 4000000000U, 255, 255, 255, 8, 8, 0);
    printf("[%ld] [%lu] [%lx] [%hd] [%hu] [%hhd] [%hhu]\n", -100000L, 100000UL, 0xdeadbeefUL, (short) 70000, 70000, 300, 300);
    printf("[%lld] [%llu] [%llx] [%lld]\n", ll, ull, ull, 0LL);
    printf("[%c] [%3c] [%-3c] [%%]\n", 'A', 'B', 'C');
    printf("[%s] [%10s] [%-10s] [%.2s] [%*s] [%-*s] [%.*s]\n", "abc", "abc", "abc", "abc", 6, "x", 6, "y", 1, "zz");
    printf("[%.0d] [%.0x] [%#.0o] [%5.0d]\n", 0, 0, 0, 0);
    for (i = 0; i < (int) (sizeof dv / sizeof dv[0]); i++)
        printf("%d: [%f] [%.2f] [%e] [%.3E] [%g] [%G] [%.10g] [%#g] [%12.4f] [%-12.3e] [%+.1f]\n",
               i, dv[i], dv[i], dv[i], dv[i], dv[i], dv[i], dv[i], dv[i], dv[i], dv[i], dv[i]);
    for (i = 0; i < (int) (sizeof big / sizeof big[0]); i++)
        printf("big %d: [%e] [%.3E] [%g] [%.15g]\n", i, big[i], big[i], big[i], big[i]);
    printf("[%.0f] [%.0f] [%.0f] [%#.0f] [%.0e] [%g] [%g] [%.2f] [%.1f]\n", 0.5, 1.5, 2.5, 3.0, 15.0, 100000.0, 1000000.0, 0.125, 0.25);
    /* (rounding of %.Na at a tie differs between C libraries) */
    printf("[%a] [%A] [%.2a] [%a] [%a] [%.1a]\n", 1.0, 3.0, 0.1, -0.5, 0.1, 1.75);
    printf("[%08.3f] [%-8.2f] [% .2f] [%+08.2f]\n", 3.14159, 2.5, 2.5, -2.5);
    n = snprintf(buf, 8, "%s-%d", "truncated", 12345);
    printf("snprintf %d [%s]\n", n, buf);
    n = sprintf(buf, "%5s|%-5s|", "ab", "cd");
    printf("sprintf %d [%s]\n", n, buf);
    printf("abc%nxyz", &n);
    printf(" n=%d\n", n);
    n = printf("%s", "");
    printf("empty %d\n", n);
    return 0;
}
