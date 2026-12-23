/* integer sums and addresses that are live while a floating operation runs */
#include <stdio.h>
#include <math.h>
struct s { int k; double d; float f; int n[4]; struct s *next; };
static struct s a[3];
static int take(int *q, int b, double d, float f, int e)
{ return q[0] * 1000 + b * 100 + (int)d * 10 + (int)f * 7 + (int)-d - (int)-f + (int)fabs(d) + e; }
static int idx(int *t, double d, float f, int i)
{ return t[i + (int)(d * 2)] + t[(int)(f + 1) - i] * t[(int)-(d - 3)] + (t + i)[(int)d]; }
static void st(struct s *p, int i, double d, float f)
{ p[i].n[(int)d] = (int)(d * f) + p[i].n[(int)f]; p[(int)f].d = p[i].d * d + (p[i].f = f / 2); p[i].n[i] += (int)(p[i].d - d); p->next[i].f -= (float)i; }
static double chain(double *x, double *y, float *z, int i, int j)
{ return x[i] - (y[j] - (x[j] * (y[i] + (z[i] - (z[j] / (x[i + 1] + y[j + 1])))))); }
static int cmps(double *x, float *z, int i, int j)
{ return (x[i] < x[j]) * 1 + (z[i] >= z[j]) * 2 + (i + j) * ((x[i] == z[i]) + (x[j] != 0)) + (z[j] > 1 ? i : j) * (fabs(x[i]) > 2); }
static long ll(long long *t, double d, int i) { t[i] += (long long)d + t[(int)d]; return (long)(t[i] * (int)d); }
int main(void)
{
    static int t[12] = { 3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, 8 };
    double x[5] = { 1.5, -2.25, 3, .5, 8 }, y[5] = { .125, 4, -1, 2, 6 }; float z[5] = { 1.5f, 2, -3, .25f, 1 };
    long long l[4] = { 1, 20, 300, 4000 };
    int i, j;
    for (i = 0; i < 3; i++) {
        printf("%d %d\n", take(t + i, i, i * 1.75, i * 2.5f, 3), idx(t + 1, i * .75, i + .5f, i));
        a[i].next = a; a[i].d = i + 1;
    }
    for (i = 0; i < 3; i++) st(a, i, i + .5, 2 - i * .5f);
    for (i = 0; i < 3; i++) printf("%.3f %.3f %d %d %d %d\n", a[i].d, (double)a[i].f, a[i].n[0], a[i].n[1], a[i].n[2], a[i].n[3]);
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) printf("%.4f %d\n", chain(x, y, z, i, j), cmps(x, z, i, j));
    for (i = 0; i < 4; i++) printf("%ld ", ll(l, i + .25, 3 - i));
    printf("\n");
    return 0;
}
