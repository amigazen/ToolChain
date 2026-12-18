/*
 * aclib/strcase.c - strcasecmp, strncasecmp (and SAS/C stricmp, strnicmp).
 */
#include <strings.h>
#include <ctype.h>

#undef tolower

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

int strncasecmp(const char *a, const char *b, size_t n)
{
    int             x, y;

    for (; n > 0; n--) {
        x = lower((unsigned char) *a++);
        y = lower((unsigned char) *b++);
        if (x != y)
            return x - y;
        if (x == 0)
            break;
    }
    return 0;
}

int strcasecmp(const char *a, const char *b)
{
    return strncasecmp(a, b, (size_t) -1);
}

int stricmp(const char *a, const char *b)
{
    return strncasecmp(a, b, (size_t) -1);
}

int strnicmp(const char *a, const char *b, size_t n)
{
    return strncasecmp(a, b, n);
}
