/* continue in do ... while goes to the test; break leaves only this loop */
#include <stdio.h>
static int a(int *v, int len, int *o) { int n = 0;
 do { int c = *v++; if (c == 0) { *o++ = 1; continue; } n += c;
      { int j; for (j = 0; j < 2; j++) if (c & 1) n++; } } while (len -= 2);
 return n; }
static int b(int *v, int len) { int n = 0;
 do { if (*v++ == 0) continue; n++; } while (--len); return n; }
static int c(int s) { int n = 0;
 switch (s >> 1) { case 0: n = 9; break; default:
  do { if (s & 1) { n += 100; continue; } n++; } while ((s -= 2) > 0); n += 1000; }
 return n; }
static int d(void) { int n = 0; do { n++; if (n) continue; n = 50; } while (0); return n; }
static int e(int x) { int i, n = 0;
 for (i = 0; i < 4; i++) { do if (x == i) break; while (++x < 3); n = n * 10 + x; }
 return n; }
static int f(int x) { int n = 0;
 do { do { if (x & 1) continue; n += 10; } while (--x & 3); if (x == 4) continue; n++; } while (x > 0);
 return n; }
int main(void) { static int v[] = {5,0,7,9,1,1,1,1}; int o[9];
 printf("%d %d %d %d %d\n", a(v,4,o), b(v,2), c(5), c(4), c(1));
 printf("%d %d %d %d\n", d(), e(0), e(2), f(9)); return 0; }
