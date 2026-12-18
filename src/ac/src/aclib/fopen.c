/*
 * aclib/fopen.c - fopen, freopen, fdopen.
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* "r" "w" "a" with "+" and "b" in any order: __ACF_ bits, dos mode */
static int parse_mode(const char *m, long *dosmode)
{
    int             f;

    switch (*m++) {
    case 'r': f = __ACF_READ; *dosmode = MODE_OLDFILE; break;
    case 'w': f = __ACF_WRITE; *dosmode = MODE_NEWFILE; break;
    case 'a': f = __ACF_WRITE | __ACF_APPEND; *dosmode = MODE_READWRITE; break;
    default: return -1;
    }
    for (; *m; m++)
        if (*m == '+')
            f |= __ACF_READ | __ACF_WRITE;
    return f;
}

FILE *fopen(const char *name, const char *mode)
{
    long            fh, dm;
    int             f;
    FILE           *fp;

    if ((f = parse_mode(mode, &dm)) < 0) {
        errno = EINVAL;
        return NULL;
    }
    fh = Open((char *) name, dm);
    if (fh == 0) {
        __ac_set_errno_dos();
        return NULL;
    }
    fp = __ac_newfile(fh, f | __ACF_OWNFH);
    if (fp == NULL)
        Close(fh);
    return fp;
}

FILE *fdopen(long fh, const char *mode)
{
    long            dm;
    int             f;

    if ((f = parse_mode(mode, &dm)) < 0) {
        errno = EINVAL;
        return NULL;
    }
    return __ac_newfile(fh, f);
}

/* Reopen in place: the FILE pointer (stdout, say) stays the same. */
FILE *freopen(const char *name, const char *mode, FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp, *nf;
    FILE           *n;

    fclose(fp);
    if (name == NULL || (n = fopen(name, mode)) == NULL)
        return NULL;
    nf = (struct __acfile *) n;
    /* fopen linked the new stream first: move it into the old FILE */
    __ac_files = nf->next;
    *af = *nf;
    af->next = __ac_files;
    __ac_files = af;
    free(nf);
    return fp;
}
