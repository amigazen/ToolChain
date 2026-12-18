/*
 * aclib/strdup.c - strdup, strndup (C23).
 */
#include <string.h>
#include <stdlib.h>

#undef memcpy

char *strdup(const char *s)
{
    size_t          n = strlen(s) + 1;
    char           *d = (char *) malloc(n);

    if (d != NULL)
        memcpy(d, s, n);
    return d;
}

char *strndup(const char *s, size_t n)
{
    char           *d;

    n = strnlen(s, n);
    d = (char *) malloc(n + 1);
    if (d != NULL) {
        memcpy(d, s, n);
        d[n] = '\0';
    }
    return d;
}
