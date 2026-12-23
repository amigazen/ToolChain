#include <stdio.h>
#include <string.h>
#define STR(x) #x
#define XS(x) STR(x)
#define ADD(a,b) a+b
#define NEG(x) -x
#define ID(x) x
#define LT(a) a <
#define P(p) p-
#define LONGS "ab   \
cd   " "e"
#define BLOCK(n, ...) { __VA_ARGS__ } total += n;
#define PAIR(a, b) a * 10 + b
static int comments(void) { int total = 0;
    BLOCK(1, /* it's one, (two */
        // don't stop here, either )
        total += PAIR(3 /* ) , ' */, // they're "quoted
            4);
        total += '/' / '/' + "//x"[2] /* "a" */;
    ) /* End of BLOCK, isn't it */
    BLOCK(2, total++; /* a multi-line
        comment, that's (all */ )
    return total; }
int main(void){ printf("%d\n", comments());
 int x=5,y=3; int *p=&x; struct {int m;} s, *q=&s; s.m=9;
printf("%d %d %d %d\n", ADD(0xe,1), ADD(x,+1), -NEG(-x), 7-NEG(y));
printf("%d %d\n", ID(q)->m, x- -y); x+=2; x<<=1; x>>=1; x|=8; printf("%d %d\n",x, x-ID(-)1);
printf("[%s] [%s]\n", LONGS, "-");
printf("%d\n", ID(8)/ID(*)p); x=ID(3)*ID(-)1; printf("%d %d\n",x, 1);
return 0; }
