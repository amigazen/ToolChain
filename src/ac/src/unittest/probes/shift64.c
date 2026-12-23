/* 64-bit shifts by each constant, whole and cut to 32 bits, in place, by op= */
#include <stdio.h>
typedef long long ll; typedef unsigned long long ull;
static ull h; static ll G = -0x123456789ABCDEFLL;
static void m(ull v) { h = (h << 7 | h >> 57) ^ v * 0x100000001B3ULL; }
struct s { int a; ll v[3]; };
#define T(k) m(x << k); m(x >> k); m((ull)(s >> k)); m((unsigned)(x >> k)); m((ull)(int)(s >> k)); \
 m((unsigned)(s * 3 >> k)); y = x; y <<= k; m(y); y = x; y >>= k; m(y); z = s; z >>= k; m((ull)z); \
 p->v[i] >>= k; m((ull)p->v[i]); p->v[i] = G ^ (ll)x; G = G >> k ^ s; m((ull)G); q = (int)((s * i + 0x40000000) >> k); m((ull)q); \
 m((unsigned)(x >> k) + (unsigned)(x << k) * (unsigned)(y >> k)); p->v[1 + (int)(x >> k & 1)] ^= (ll)(x << k);
static void f(ull x, ll s, struct s *p, int i) { ull y; ll z; int q;
 T(1) T(2) T(3) T(4) T(5) T(6) T(7) T(8) T(9) T(10) T(11) T(12) T(13) T(14) T(15) T(16)
 T(17) T(18) T(19) T(20) T(21) T(22) T(23) T(24) T(25) T(26) T(27) T(28) T(29) T(30) T(31)
 T(32) T(33) T(39) T(40) T(41) T(47) T(48) T(49) T(55) T(56) T(62) T(63) }
static int g(int a, int b, int c, int d) { return (int)(((ll)a * b + 0x40000000) >> 31) * c + (int)(((ll)c * d - (ll)a * b + 0x8000) >> 16) - d; }
int main(void) { struct s t; int i; ull x = 0x8123456789ABCDEFULL; t.a = 1; t.v[0] = 5; t.v[1] = -77; t.v[2] = 1LL << 40;
 for (i = 0; i < 60; i++) { x = x * 6364136223846793005ULL + 1442695040888963407ULL; f(x, (ll)(x ^ x << 21), &t, i % 3);
  m((ull)g((int)x, (int)(x >> 32), i * 99991, (int)(x >> 9))); if (i % 12 == 0) printf("%08lx%08lx\n", (unsigned long)(h >> 32) & 0xffffffffUL, (unsigned long)h & 0xffffffffUL); }
 return 0; }
