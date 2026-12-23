/* ++, -- and op= on bit-fields, floats and narrow types; values used */
#include <stdio.h>
struct b { unsigned a : 5, b : 11, z : 16; int k; };
static void t(int one) {
    float f[4] = { 1, 2, 3, 4 }; double d[4] = { 1, 2, 3, 4 }; struct b b[3] = { { 30, 100, 7, 5 }, { 4, 200, 8, 6 } }; int i = 0, x, y, z; float g; double h;
    unsigned char c[4] = { 255, 254, 3, 4 }; short s[4] = { -1, 32767, 3, 4 }; signed char sc[2] = { -128, 5 };
    g = f[i++]++; h = d[i++]--; printf("%d %g %g %g %g\n", i, g, h, f[0], d[1]);
    i = 0; g = ++f[i++]; h = --d[i++]; printf("%d %g %g %g %g\n", i, g, h, f[0], d[1]);
    i = 0; { float *p = f; double *q = d; ++*p++; --*q++; (*p++)++; *q++ += 2; printf("%d %d %g %g %g %g\n", (int) (p - f), (int) (q - d), f[0], f[1], d[0], d[1]); }
    b[0].a++; b[0].b--; x = b[0].a++; y = b[0].a++; z = b[1].b--; printf("%d %d %d %d %d %d %d\n", b[0].a, b[0].b, b[0].z, x, y, z, b[1].b);
    x = ++b[0].a; y = --b[1].b; ++b[i++].z; b[i++].a--; printf("%d %d %d %d %d %d\n", i, x, y, b[0].z, b[1].a, b[0].k);
    x = b[0].a = 77 * one; y = b[0].b = 5; i = 0; b[i++].z = 9; z = b[1].z += 3; printf("%d %d %d %d %d %d %d\n", i, x, y, z, b[0].a, b[0].z, b[1].z);
    x = c[0]++; y = ++c[1]; z = c[2]--; printf("%d %d %d %d %d %d\n", x, y, z, c[0], c[1], c[2]);
    x = s[0]++; y = ++s[1]; z = --sc[0]; printf("%d %d %d %d %d %d\n", x, y, z, s[0], s[1], sc[0]);
    if ((c[3] += 253) == 1) printf("wrap\n"); if ((s[2] -= 4) < 0) printf("neg %d\n", (s[3] <<= 13) >> 1); if (--b[0].b) printf("nz\n"); if (b[0].b -= 4) printf("bad\n"); while (b[0].b++ < 3) printf("w%d\n", b[0].b);
    for (b[1].a = 0; b[1].a < 3; b[1].a++) printf("l%d\n", b[1].a);
}
int main(void) { t(1); return 0; }
