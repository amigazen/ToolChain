/* ac.lib test: <stdlib.h> conversions, sorting, memory, atexit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

static int cmp(const void *a, const void *b)
{
    int x = *(const int *) a, y = *(const int *) b;
    return x < y ? -1 : x > y;
}

static void bye1(void) { printf("bye1\n"); }
static void bye2(void) { printf("bye2\n"); }

int main(void)
{
    static const char *nums[] = { "42", "  -17xyz", "0x1F", "0777", "+9", "abc",
        "2147483647", "-2147483648", "z", "  0x", "08" };
    static const char *dbl[] = { "3.5", "-0.25e2", "1e-5", ".5", "6.02214076e23",
        "1.7976931348623157e308", "4.9e-324", "1e-310", "inf", "nan", "0x1.8p1", "12abc", "e5",
        "123456789012345678901234", "0.000000000000000000001" };
    int v[20], i, *found, key;
    char *end, *m;
    long l;
    unsigned long sum;
    div_t d;
    ldiv_t ld;

    for (i = 0; i < (int) (sizeof nums / sizeof nums[0]); i++) {
        errno = 0;
        l = strtol(nums[i], &end, 0);
        printf("strtol(%s) = %ld rest=[%s] erange=%d\n", nums[i], l, end, errno == ERANGE);
        errno = 0;
        if (strchr(nums[i], '-') == NULL)     /* negative wraps by long size */
            printf("  strtoul = %lu erange=%d atoi=%d\n", strtoul(nums[i], &end, 0), errno == ERANGE, atoi(nums[i]));
    }
    /* 32-bit long: overflow saturates with ERANGE (self-checking) */
    if (sizeof(long) == 4) {
        errno = 0;
        l = strtol("2147483648", &end, 10);
        printf("ovf1 %d\n", l == LONG_MAX && errno == ERANGE && *end == 0);
        errno = 0;
        l = strtol("-2147483649", &end, 10);
        printf("ovf2 %d\n", l == LONG_MIN && errno == ERANGE);
        errno = 0;
        printf("ovf3 %d\n", strtoul("4294967296", &end, 10) == ULONG_MAX && errno == ERANGE);
        errno = 0;
        printf("ovf4 %d\n", strtoul("4294967295", &end, 10) == ULONG_MAX && errno == 0);
        printf("ovf5 %d\n", strtoul("-1", &end, 10) == ULONG_MAX);
    }
    else
        printf("ovf1 1\novf2 1\novf3 1\novf4 1\novf5 1\n");
    printf("base36 %ld base2 %ld\n", strtol("zz", NULL, 36), strtol("1011", NULL, 2));
    printf("ll %lld %llu\n", strtoll("-9223372036854775808", NULL, 10), strtoull("18446744073709551615", NULL, 10));
    for (i = 0; i < (int) (sizeof dbl / sizeof dbl[0]); i++) {
        double r = strtod(dbl[i], &end);

        printf("strtod(%s) = %.15g rest=[%s]\n", dbl[i], r, end);
    }
    printf("atof %.3f\n", atof("  2.5"));
    for (i = 0; i < 20; i++)
        v[i] = (i * 7919) % 101 - 50;
    qsort(v, 20, sizeof v[0], cmp);
    for (i = 0; i < 20; i++)
        printf("%d ", v[i]);
    printf("\n");
    key = v[13];
    found = (int *) bsearch(&key, v, 20, sizeof v[0], cmp);
    printf("bsearch %d %d\n", found != NULL ? (int) (found - v) : -1, bsearch(&i, v, 0, 4, cmp) == NULL);
    d = div(-17, 5);
    ld = ldiv(17L, -5L);
    printf("div %d %d %ld %ld abs %d %ld %lld\n", d.quot, d.rem, ld.quot, ld.rem, abs(-3), labs(-4L), llabs(-5LL));
    sum = 0;
    m = NULL;
    for (i = 1; i < 200; i++) {
        char *n = (char *) realloc(m, (size_t) i * 37);
        if (n == NULL) { printf("realloc failed\n"); return 1; }
        m = n;
        m[i * 37 - 1] = (char) i;
        sum += (unsigned char) m[(i - 1) * 37 > 0 ? (i - 1) * 37 - 1 : 0];
    }
    free(m);
    m = (char *) calloc(1000, 3);
    for (i = 0; i < 3000; i++)
        sum += m[i];
    free(m);
    printf("mem %lu\n", sum);
    for (i = 0; i < 100; i++)
        if (rand() > RAND_MAX) { printf("rand range\n"); break; }
    atexit(bye1);
    atexit(bye2);
    printf("exit 5\n");
    exit(5);
    return 0;
}
