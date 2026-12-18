/*
 * aclib/qsort.c - qsort (shell sort: small, no recursion, no stack
 * growth) and bsearch.
 */
#include <stdlib.h>

static void swap(char *a, char *b, size_t n)
{
    char            t;

    while (n-- > 0) {
        t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

void qsort(void *base, size_t n, size_t size,
           int (*cmp)(const void *, const void *))
{
    char           *b = (char *) base;
    size_t          gap, i, j;

    for (gap = 1; gap < n / 3; gap = gap * 3 + 1)
        ;
    for (; gap > 0; gap /= 3)
        for (i = gap; i < n; i++)
            for (j = i; j >= gap
                 && (*cmp)(b + (j - gap) * size, b + j * size) > 0; j -= gap)
                swap(b + (j - gap) * size, b + j * size, size);
}

void *bsearch(const void *key, const void *base, size_t n, size_t size,
              int (*cmp)(const void *, const void *))
{
    const char     *b = (const char *) base, *m;
    int             r;

    while (n > 0) {
        m = b + (n / 2) * size;
        r = (*cmp)(key, m);
        if (r == 0)
            return (void *) m;
        if (r > 0) {
            b = m + size;
            n = n - n / 2 - 1;
        }
        else
            n /= 2;
    }
    return NULL;
}
