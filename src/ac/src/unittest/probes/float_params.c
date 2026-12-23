/* a double argument is rounded for a float parameter */
#include <stdio.h>
static double keep(float f) { return f; }
static double two(float a, double b, float c) { return a * 1e6 + b + c; }
double glob(float f) { return (double) f * 3; }
static double (*fp)(float) = keep;
static int cmp(float a, float b) { return a == b; }
int main(void)
{
    double d = 0.1, e = 16777217.0; int i = 3; float f = 0.1f;
    printf("%d %d %d\n", keep(d) == 0.1, keep(d) == (double) 0.1f, keep(0.1) == (double) 0.1f);
    printf("%.1f %.1f %.1f\n", keep(e), fp(e), glob(e));
    printf("%d %d\n", fp((i + 0.5) * d) == (double) (float) ((i + 0.5) * d), cmp(d, f));
    printf("%.1f %.1f\n", two(e, e, e), two(1.5, d * 10, i));
    return 0;
}
