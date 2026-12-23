/* locals, members and elements more than 32K from their base register */
#include <stdio.h>
#include <string.h>
struct big { char pad[32764]; long long ll; double d; char more[40000]; struct big *self; short s; unsigned char c; int x[3]; };
static struct big sb;
static int take(int *a, int b, double d, const char *s, int e) { return a[0] * 1000 + b * 100 + (int)d * 10 + (int)strlen(s) + e; }
static int locals(int n)
{
    int near1 = n, *p; short sh; char a[50000]; int x[3]; double d; long long ll; unsigned char uc; char str[8]; int far1, far2; volatile int v;
    struct { int a, b, c; } q, w;
    memset(a, 0, sizeof a); strcpy(str, "abc");
    p = x; far1 = n * 2; far2 = far1; near1 += far2; sh = far1; uc = 250; uc += n; v = 3;
    x[0] = near1; x[1] = far1 + sh; x[2] = uc; d = n + 0.5; ll = (long long)n << 33; ll += far1; ll++;
    q.a = far1; q.b = x[1]; q.c = v; w = q; w.b += w.a; w.c -= q.b; far1 <<= 1; far2 ^= far1; far1++; --far2;
    if (far1 < far2) near1++; if (far1 == 0 || far2 > 5) near1--; if (!uc) near1 = 0;
    a[49999] = 7; a[n] = 1; p[1]++;
    v = take(&x[0], far1, d, str, far2) + take(p, w.b, d * 2, str + 1, w.c);
    return v + (int)(ll >> 32) + (int)ll + a[49999] + a[n] + near1 + q.a + w.a + x[1];
}
static double members(struct big *b, int i)
{
    b->ll = ((long long)i << 32) + 5; b->ll--; b->d = i / 2.0; b->d += 1; b->self = b; b->self->self->s = i; b->s += 3; b->c = b->s; b->c = ~b->c;
    b->x[0] = b->s; b->x[1] = b->x[0] + b->c; b->x[2] = b->x[1]; b->x[i & 1] -= 2;
    b = b->self;
    return b->d + (double)(b->ll >> 32) + (int)b->ll + b->s + b->c + b->x[0] * 3 + b->x[1] * 5 + b->x[2];
}
int main(void)
{
    int i;
    for (i = 0; i < 5; i++) printf("%d %.2f\n", locals(i * 7 - 1 + (i == 0)), members(&sb, i * 11));
    return 0;
}
