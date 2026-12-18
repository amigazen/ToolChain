/*
 * aclib/fputs.c - fputs, puts, fgets.
 */
#include "aclib.h"
#include <string.h>

#undef getc
#undef putc

int fputs(const char *s, FILE *fp)
{
    size_t          n = strlen(s);

    if (n == 0)
        return 0;
    return fwrite(s, 1, n, fp) == n ? 0 : EOF;
}

int puts(const char *s)
{
    if (fputs(s, stdout) == EOF || putc('\n', stdout) == EOF)
        return EOF;
    return 0;
}

char *fgets(char *s, int n, FILE *fp)
{
    char           *d = s;
    int             c;

    if (n <= 0)
        return NULL;
    while (--n > 0) {
        if ((c = getc(fp)) == EOF) {
            if (d == s || (fp->_flags & _IOERR))
                return NULL;
            break;
        }
        *d++ = (char) c;
        if (c == '\n')
            break;
    }
    *d = '\0';
    return s;
}
