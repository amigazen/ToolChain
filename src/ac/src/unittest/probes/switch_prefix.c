/* Statements and labels before the first case of a switch (C89 6.6.4.2) */
#include <stdio.h>
static int a(int x){ switch(x){ r0: return 9; case 1: return 1; default: if (x==7) goto r0; } return -1; }
static int b(int x){ int r=0; switch(x){ r+=100; case 4: r+=4; break; } return r; }
static int c(int x){ int r=0; switch(x){ L: r+=1000; case 1: r+=1; if (r<2000) goto L; } return r; }
static int d(int x){ int r=5; switch(x){ r=7; } return r; }
static int e(int x){ int r=0; switch(x){ M: r+=50; { case 2: r+=2; } if (r<50) goto M; } return r; }
static int f(int x){ int r=0; switch(x){ N: r+=10; break; case 3: r=3; goto N; default: r=1; } return r; }
int main(void){ printf("%d %d %d %d\n", a(1), a(5), a(7), a(2));
 printf("%d %d\n", b(4), b(0)); printf("%d %d\n", c(1), c(9)); printf("%d %d\n", d(0), d(1));
 printf("%d %d\n", e(2), e(0)); printf("%d %d %d\n", f(3), f(0), f(9)); return 0; }
