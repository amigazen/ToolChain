/*
 * aclib/tmpfile.c - tmpnam, tmpfile (in T:, removed when closed).
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>

char *tmpnam(char *s)
{
    static char     buf[L_tmpnam];
    static unsigned long count;
    unsigned long   n, task;
    char           *p;
    int             i;

    if (s == NULL)
        s = buf;
    task = (unsigned long) FindTask(NULL);
    strcpy(s, "T:ac_");
    p = s + 5;
    n = task ^ (++count << 20);
    for (i = 0; i < 8; i++, n >>= 4)
        *p++ = "0123456789abcdef"[n & 15];
    *p++ = '.';
    n = count;
    for (i = 0; i < 4; i++, n >>= 4)
        *p++ = "0123456789abcdef"[n & 15];
    *p = '\0';
    return s;
}

FILE *tmpfile(void)
{
    char            name[L_tmpnam];
    FILE           *fp;

    tmpnam(name);
    fp = fopen(name, "w+");
    if (fp != NULL) {
        fp->_tmpname = strdup(name);
        if (fp->_tmpname == NULL) {
            fclose(fp);
            remove(name);
            return NULL;
        }
    }
    return fp;
}
