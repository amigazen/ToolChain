/*
 * aclib/mb.c - multibyte functions for the "C" locale: one byte is
 * one character.
 */
#include <stdlib.h>

int mblen(const char *s, size_t n)
{
    if (s == NULL)
        return 0;
    if (n == 0)
        return -1;
    return *s != '\0';
}

int mbtowc(wchar_t *pwc, const char *s, size_t n)
{
    if (s == NULL)
        return 0;
    if (n == 0)
        return -1;
    if (pwc != NULL)
        *pwc = (unsigned char) *s;
    return *s != '\0';
}

int wctomb(char *s, wchar_t wc)
{
    if (s == NULL)
        return 0;
    if (wc > 255)
        return -1;
    *s = (char) wc;
    return 1;
}

size_t mbstowcs(wchar_t *d, const char *s, size_t n)
{
    size_t          i;

    for (i = 0; i < n; i++)
        if ((d[i] = (unsigned char) s[i]) == 0)
            return i;
    return n;
}

size_t wcstombs(char *d, const wchar_t *s, size_t n)
{
    size_t          i;

    for (i = 0; i < n; i++) {
        if (s[i] > 255)
            return (size_t) -1;
        if ((d[i] = (char) s[i]) == '\0')
            return i;
    }
    return n;
}
