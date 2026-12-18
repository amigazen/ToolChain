/*
 * sret_test.c - struct and union return (SAS/C hidden result pointer)
 *
 * Build and run (AC: assigned):
 *   AC LINK -o sret_test sret_test.c
 *   sret_test
 * Expected output:
 *   65 -3 2 14
 *   4 3
 *   7 1094861636
 *   15 32
 *   100 203
 *   5 77 8
 */
#include <stdio.h>
#include <stdarg.h>
struct s1 { char c; };
struct s4 { long a; };
struct s8 { long a, b; };
struct s20 { long a, b, c, d, e; };
union u { long l; char c[6]; };
static struct s1 f1(int x) { struct s1 r; r.c = (char) x; return r; }
struct s4 f4(long x) { struct s4 r; r.a = x; return r; }
struct s8 f8(long x, long y) { struct s8 r; r.a = x; r.b = y; return r; }
struct s20 f20(long x) { struct s20 r; r.a = x; r.b = x+1; r.c = x+2; r.d = x+3; r.e = x+4; return r; }
union u fu(long x) { union u r; r.l = x; return r; }
struct s8 swap(struct s8 v) { struct s8 r; r.a = v.b; r.b = v.a; return r; }
struct s8 rec(int n) { struct s8 r; if (n == 0) { r.a = 0; r.b = 1; return r; } r = rec(n - 1); r.a += n; r.b *= 2; return r; }
struct s8 va(int n, ...) { va_list ap; struct s8 r; va_start(ap, n); r.a = va_arg(ap, long); r.b = va_arg(ap, long) + n; va_end(ap); return r; }
static struct s4 g4;
struct s4 cond(int c) { return c ? f4(5) : g4; }
int main(void)
{
    struct s8 (*fp)(long, long) = f8;
    struct s20 t;
    struct s8 q;
    g4.a = 77;
    t = f20(10);
    printf("%d %ld %ld %ld\n", f1(65).c, f4(-3).a, f8(1, 2).b, t.e);
    q = swap(f8(3, 4));
    printf("%ld %ld\n", q.a, q.b);
    printf("%ld %ld\n", fp(7, 8).a, fu(0x41424344L).l);
    q = rec(5); printf("%ld %ld\n", q.a, q.b);
    q = va(3, 100L, 200L); printf("%ld %ld\n", q.a, q.b);
    printf("%ld %ld %ld\n", cond(1).a, cond(0).a, f20(1).c + f20(2).d);
    return 0;
}
