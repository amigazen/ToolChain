/*
 * aclib/fmisc.c - the function forms of feof, ferror, clearerr, fileno;
 * remove, rename.
 */
#include "aclib.h"
#include <errno.h>

#undef feof
#undef ferror
#undef clearerr
#undef fileno

int feof(FILE *fp) { return fp->_flags & _EOF; }
int ferror(FILE *fp) { return fp->_flags & _IOERR; }
void clearerr(FILE *fp) { fp->_flags &= ~(_EOF | _IOERR); }
long fileno(FILE *fp) { return fp->_unit; }

int remove(const char *name)
{
    if (DeleteFile((char *) name))
        return 0;
    __ac_set_errno_dos();
    return -1;
}

int rename(const char *from, const char *to)
{
    if (Rename((char *) from, (char *) to))
        return 0;
    __ac_set_errno_dos();
    return -1;
}
