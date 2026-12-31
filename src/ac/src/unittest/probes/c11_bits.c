/*
 * Four things FFmpeg 7 needs: declarations after "case 1:;" with the scope
 * of the switch, 3 * 120u as a long long initializer, a static_assert
 * message of several strings, and hexadecimal floating constants.
 */
#include <stdio.h>
#include <string.h>

#define CHECK(a, n) _Static_assert(sizeof(a) == n, "size of " #a " is not " #n);
CHECK("ab", 3)
_Static_assert(1, "one" "two");

static const struct { unsigned long long pps; int w, h; } levels[] = {
    [1] = {1280*720*24, 1280, 20},
    [2] = {7680*4320*120u, 7680, 240},
    [3] = {-3 * 100, 1, 2},
};
long long neg = -7 * 3, big = 65535u * 65537u, ov = 65536u * 65536u;

static int twice(int x) { return 2 * x; }

static int sw(int x)
{
    int r = 100;

    switch (x) {
        int early;
    case 1:;
        int r = twice(x);
        int s[3] = {r, r + 1, r + 2};
        early = s[2];
        return early + s[1];
    case 2:
        r = 5;
        printf("inner %d\n", r);
        break;
    case 3: ;
        struct { short a; long b; } t = {x, 9};
        printf("%d %ld\n", t.a, t.b);
        /* fall through */
    default:;
        const char *p = "dflt";
        double d = x * 1.5;
        printf("%s %g\n", p, d);
    }
    return r;
}

static int nested(int a, int b)
{
    int v = a, n;

    for (n = 0; n < 3; n++) {
        switch (a + n) {
        case 1:;
            int v = b * 2;
            switch (v) {
            case 4:;
                int v = 77;
                printf("v %d\n", v);
                break;
            default:
                goto out;
            }
            printf("v %d\n", v);
            continue;
        case 2:;
            int w = b + n;
            printf("w %d\n", w);
        }
    }
out:
    return v;
}

static void show(double d)
{
    union { double d; unsigned int w[2]; } u;
    int one = 1, le = *(char *) &one;

    u.d = d;
    printf("%08x%08x\n", u.w[le], u.w[!le]);
}

int main(void)
{
    static const double t[] = {
        0x1p63, 0x1.8p-1, 0x.8p0, 0xA.8p+3, 0x1.fffffffffffffp1023, 0x1p-1074,
        0x1.fffffffffffff8p0, 0x1.00000000000008p0, 0x1.00000000000008001p0,
        0x123456789abcdefp-4, 0x0p0, 0x1.p2, 0xep1, 0X1P-1022,
        0x0.00000000000000000001p80, -0x1p63, 0x1.921fb54442d18p+1,
        0.5, 0., 0e5, 0x1e, 1e3, .25e1
    };
    float f = 0x1.99999ap-4f;
    int i;

    for (i = 0; i < (int) (sizeof(t) / sizeof(t[0])); i++)
        show(t[i]);
    show(f);
    printf("%d %d\n", (int) sizeof(0x1p0f), 0x1p3 == 8.0);
    for (i = 1; i <= 3; i++)
        printf("%lu %lu %d\n", (unsigned long) (levels[i].pps >> 32) & 0xffffffffUL,
               (unsigned long) levels[i].pps & 0xffffffffUL, levels[i].w);
    printf("%ld %lu %lu\n", (long) neg, (unsigned long) big, (unsigned long) ov);
    for (i = 0; i < 5; i++)
        printf("sw %d\n", sw(i));
    printf("nested %d\n", nested(1, 2));
    printf("nested %d\n", nested(0, 5));
    return 0;
}
