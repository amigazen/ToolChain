/*
 * aclib/getenv.c - getenv (dos.library GetVar: local, then global
 * variables) and system (SystemTagList).
 *
 * Each getenv() result has a buffer of its own, kept until exit, so
 * earlier results stay valid.
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>

char *getenv(const char *name)
{
    char            buf[256], *r;
    long            n;

    n = GetVar((char *) name, buf, (long) sizeof buf, 0L);
    if (n < 0)
        return NULL;
    r = (char *) malloc((size_t) n + 1);
    if (r != NULL)
        memcpy(r, buf, (size_t) n + 1);
    return r;
}

int system(const char *cmd)
{
    if (cmd == NULL)
        return 1;               /* there is a command processor */
    fflush(NULL);
    return (int) SystemTagList((char *) cmd, NULL);
}
