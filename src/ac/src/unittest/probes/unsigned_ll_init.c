/* 64-bit statics from constants of narrower types keep the type's sign */
#include <stdio.h>
#include <limits.h>
union u { int i; long long ll; };
static long long a = UINT_MAX - 10, b = 0x80000000u + 1, c = -5, d = INT_MIN;
static unsigned long long e = UINT_MAX, f = -1, g = ~0u, h = 0xF0000000u >> 1;
static union u i = { .ll = UINT_MAX - 48000 * 10 };
static struct { char c; long long v[3]; } s = { 1, { UINT_MAX - 1, -2, (unsigned)-3 } };
static void p(long long v) { printf("%08lx%08lx\n", (unsigned long)(v >> 32) & 0xffffffffUL, (unsigned long)v & 0xffffffffUL); }
int main(void) { p(a); p(b); p(c); p(d); p(e); p(f); p(g); p(h); p(i.ll); p(s.v[0]); p(s.v[1]); p(s.v[2]); return 0; }
