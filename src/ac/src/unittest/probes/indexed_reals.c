/* doubles, floats and 64-bit values reached through an index in a register */
#include <stdio.h>
static double gd[6]; static float gf[6]; static long long gl[6];
typedef struct { int pad; double d[6]; float f[6]; long long l[6]; } T;
static double id(double x) { return x; }
static double rd(double *d, int i) { return d[i]; }
static double rds(T *t, short i) { return t->d[i + 1]; }
static double neg(double *d, int i) { return -d[i]; }
static double sq(double *d, float *f, int i, int j) { return d[i] * d[j] + f[i] / d[i * j] - (int)d[j]; }
static float fcv(double *d, int i) { return (float)d[i]; }
static long long rl(long long *l, int i) { return l[i]; }
static double tern(double *d, int i, int j) { return i > j ? d[i] : d[j * 1]; }
static int cmp(double *d, int i, int j) { return (d[i] < d[j]) + 2 * (d[i] == d[j]) + 4 * (d[i] != 0) + (d[j] ? 8 : 0); }
static double inc(double *d, float *f, int i, int j)
{ double r = d[i]++; d[j]++; ++d[i]; r += --d[j] * 10; r += f[i]++; f[j]--; ++f[i]; r += d[i * j]-- + --f[j]; return r; }
static double ptrs(double *d, float *f) { double r = *d++; r += *d++; (*d)++; r += (*d)-- * *f++; (*f)++; return r + *d + *f; }
static double nest(T *t, int i) { return id(t->d[i]++) + t->d[i + 2] * (t->f[i]++ + id(--t->d[i + 1])); }
static void asg(T *t, int i, int j, double x) { t->d[i] = x; t->d[j] = t->d[i] + 1; t->d[i] += t->d[j]; t->d[j] *= 2; t->f[i] = t->d[i]; t->l[j] = t->l[i] = t->d[j]; t->d[i] /= t->f[j] = 4; }
static void show(void) { int i; for (i = 0; i < 6; i++) printf("%.3f/%.3f/%ld ", gd[i], (double)gf[i], (long)(gl[i] >> 28)); printf("\n"); }
int main(void)
{
    static T t; int i;
    for (i = 0; i < 6; i++) { gd[i] = i * 1.7 + 0.3; gf[i] = i * 0.5f; gl[i] = (long long)i << 30; t.d[i] = i + .125; }
    for (i = 0; i < 5; i++) {
        printf("%.4f %.4f %.4f %.4f %.4f ", rd(gd, i), rds(&t, i), neg(gd, i), sq(gd, gf, 1, i), (double)fcv(gd, i));
        printf("%ld %.4f %d %.3f\n", (long)(rl(gl, i) >> 28), tern(gd, i, 2), cmp(gd, i, 2), id(gd[i]) + id(gd[5 - i]));
    }
    printf("%.4f\n", inc(gd, gf, 1, 2)); show();
    printf("%.4f\n", inc(gd, gf, 2, 1)); show();
    for (i = 0; i < 5; i++) asg(&t, i, i + 1, i * 3.5);
    for (i = 0; i < 6; i++) printf("%.3f %.3f %ld\n", t.d[i], (double)t.f[i], (long)t.l[i]);
    printf("%.4f\n", ptrs(gd, gf)); printf("%.4f\n", nest(&t, 2)); show();
    for (i = 0; i < 6; i++) printf("%.3f %.3f\n", t.d[i], (double)t.f[i]);
    return 0;
}
