/*
 * aclib/string.c - the less used <string.h> functions (memcpy, strlen
 * and the like are memfast.s over crt/ac_string.s).
 */
#include <string.h>
#include <stdlib.h>

#undef memcpy
#undef memset

void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = (const unsigned char *) s;

    for (; n > 0; n--, p++)
        if (*p == (unsigned char) c)
            return (void *) p;
    return NULL;
}

void *memccpy(void *d, const void *s, int c, size_t n)
{
    unsigned char  *dp = (unsigned char *) d;
    const unsigned char *sp = (const unsigned char *) s;

    for (; n > 0; n--)
        if ((*dp++ = *sp++) == (unsigned char) c)
            return dp;
    return NULL;
}

char *strncpy(char *d, const char *s, size_t n)
{
    char           *r = d;

    for (; n > 0 && *s != '\0'; n--)
        *d++ = *s++;
    for (; n > 0; n--)
        *d++ = '\0';
    return r;
}

char *strcat(char *d, const char *s)
{
    strcpy(d + strlen(d), s);
    return d;
}

char *strncat(char *d, const char *s, size_t n)
{
    char           *p = d + strlen(d);

    for (; n > 0 && *s != '\0'; n--)
        *p++ = *s++;
    *p = '\0';
    return d;
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (; n > 0; n--, a++, b++) {
        if (*a != *b)
            return (unsigned char) *a - (unsigned char) *b;
        if (*a == '\0')
            break;
    }
    return 0;
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char) c)
            return (char *) s;
        if (*s == '\0')
            return NULL;
    }
}

char *strrchr(const char *s, int c)
{
    const char     *r = NULL;

    for (;; s++) {
        if (*s == (char) c)
            r = s;
        if (*s == '\0')
            return (char *) r;
    }
}

size_t strspn(const char *s, const char *acc)
{
    const char     *p = s;

    while (*p != '\0' && strchr(acc, *p) != NULL)
        p++;
    return (size_t) (p - s);
}

size_t strcspn(const char *s, const char *rej)
{
    const char     *p = s;

    while (*p != '\0' && strchr(rej, *p) == NULL)
        p++;
    return (size_t) (p - s);
}

char *strpbrk(const char *s, const char *acc)
{
    s += strcspn(s, acc);
    return *s != '\0' ? (char *) s : NULL;
}

char *strstr(const char *s, const char *f)
{
    size_t          n = strlen(f);

    if (n == 0)
        return (char *) s;
    for (; (s = strchr(s, *f)) != NULL; s++)
        if (strncmp(s, f, n) == 0)
            return (char *) s;
    return NULL;
}

char *strtok_r(char *s, const char *delim, char **save)
{
    char           *e;

    if (s == NULL)
        s = *save;
    s += strspn(s, delim);
    if (*s == '\0') {
        *save = s;
        return NULL;
    }
    e = s + strcspn(s, delim);
    if (*e != '\0')
        *e++ = '\0';
    *save = e;
    return s;
}

char *strtok(char *s, const char *delim)
{
    static char    *save = "";

    return strtok_r(s, delim, &save);
}

size_t strnlen(const char *s, size_t n)
{
    const char     *p = (const char *) memchr(s, 0, n);

    return p != NULL ? (size_t) (p - s) : n;
}

/* "C" locale only */
int strcoll(const char *a, const char *b)
{
    return strcmp(a, b);
}

size_t strxfrm(char *d, const char *s, size_t n)
{
    size_t          k = strlen(s);

    if (k < n)
        strcpy(d, s);
    return k;
}

char *stpcpy(char *d, const char *s)
{
    while ((*d = *s++) != '\0')
        d++;
    return d;
}

size_t strlcpy(char *d, const char *s, size_t n)
{
    size_t          k = strlen(s);

    if (n > 0) {
        size_t          c = k < n - 1 ? k : n - 1;

        memcpy(d, s, c);
        d[c] = '\0';
    }
    return k;
}

size_t strlcat(char *d, const char *s, size_t n)
{
    size_t          k = strnlen(d, n);

    if (k == n)
        return n + strlen(s);
    return k + strlcpy(d + k, s, n - k);
}
