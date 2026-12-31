/*
 * p->t[2] = f() with a 64-bit element: the result came back to D0:D1 while
 * D0 was still the index in the address, so it was stored somewhere else.
 * The index is only in D0 when it has been given a place on the stack.
 */
#include <stdio.h>

typedef struct { int first; long long w[8]; double d[4]; } FD;

static FD a[8];
static int calls;

long long gt(void) { calls++; return 0x0000001000000020LL * calls; }
double gd(void) { calls++; return calls + 0.5; }
long long gs(void) { calls++; return 0x0000000100000005LL * calls; }
int use2(int x, int y) { return (x ^ y) & 7; }
FD *mk(int i) { return &a[i & 7]; }
int use(int a1, int b, int c, int d, int e, int f)
{
    return a1 + b + c + d + e + f;
}

int constant(int n)
{
    int b = n, c = n + 1, d = n + 2, e = n + 3, g = n + 4, k;

    for (k = 0; k < 8; k++) {
        FD *fd = mk(k);
        if (!fd)
            return -1;
        fd->w[2] = gt();
        b += use(b & 7, c & 7, d & 7, e & 7, g & 7, k);
        fd->w[3] = gt();
        c += b & 15; d += c & 15; e += d & 15; g += e & 15;
        fd->w[2] += gt();
        fd->d[2] = gd();
        fd->d[3] = gd();
        b += use(b & 7, c & 7, d & 7, e & 7, g & 7, k);
    }
    return b + c + d + e + g;
}

int variable(int n, int i)
{
    int b = n, c = n + 1, d = n + 2, e = n + 3, g = n + 4, k;

    for (k = 0; k < 8; k++) {
        FD *fd = mk(k);
        fd->w[i] = gt();
        b += use(b & 7, c & 7, d & 7, e & 7, g & 7, k);
        c += b & 15; d += c & 15; e += d & 15; g += e & 15;
        fd->w[i + 1] = gt();
        fd->d[i] = gd();
        mk(k + 1)->w[i] = gt();
        b += use(b & 7, c & 7, d & 7, e & 7, g & 7, k);
    }
    return b + c + d + e + g;
}

/* more busy variables than registers: the shared index 16 lives in memory */
int crowded(int n, int *q)
{
    int k, v0 = n + 0, v1 = n + 1, v2 = n + 2, v3 = n + 3, v4 = n + 4;
    int *p0 = q + 0, *p1 = q + 1, *p2 = q + 2, *p3 = q + 3;

    for (k = 0; k < 8; k++) {
        FD *fd = mk(k);
        v0 += use2(v0, v1);
        v1 += use2(v1, v2);
        v2 += use2(v2, v3);
        v3 += use2(v3, v4);
        v4 += use2(v4, v0);
        *p0 += *p0 + 1; p0++;
        *p1 += *p1 + 1; p1++;
        *p2 += *p2 + 1; p2++;
        *p3 += *p3 + 1; p3++;
        fd->w[2] = gs();
        fd->first = k;
        fd->w[2] = gs();
        fd->first = k;
    }
    return v0 + v1 + v2 + v3 + v4 + *p0 + *p1 + *p2 + *p3;
}

int main(void)
{
    static int q[16];
    int i, j;

    printf("%d\n", constant(3));
    for (i = 0; i < 3; i++)
        printf("%d\n", variable(i, i));
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 8; j++)
            printf("%d:%d ", (int) (a[i].w[j] >> 32), (int) a[i].w[j]);
        for (j = 0; j < 4; j++)
            printf("%g ", a[i].d[j]);
        printf("\n");
    }
    printf("%d\n", crowded(3, q));
    for (i = 0; i < 8; i++)
        printf("%d:%d ", (int) (a[i].w[2] >> 32), (int) a[i].w[2]);
    printf("\n");
    return 0;
}
