/*
 * aclib/fseek.c - fseek, ftell, rewind, fgetpos, fsetpos.
 */
#include "aclib.h"
#include <errno.h>

#undef rewind

long ftell(FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;
    long            pos;

    if (!(fp->_flags & _BUSY) || fp->_unit == 0)
        return -1L;
    pos = Seek(fp->_unit, 0L, OFFSET_CURRENT);
    if (pos < 0) {
        errno = EBADF;
        return -1L;
    }
    if (af->writing)
        return pos + (long) (fp->_bp - fp->_buff);
    return pos - (long) (fp->_bend - fp->_bp) - (af->ungot ? 1 : 0);
}

int fseek(FILE *fp, long off, int whence)
{
    struct __acfile *af = (struct __acfile *) fp;
    long            mode;

    if (!(fp->_flags & _BUSY) || fp->_unit == 0) {
        errno = EBADF;
        return -1;
    }
    if (af->writing) {
        if (__ac_flush(fp) < 0)
            return -1;
    }
    else if (whence == SEEK_CUR)
        off = off - (long) (fp->_bend - fp->_bp) - (af->ungot ? 1 : 0);
    mode = whence == SEEK_SET ? OFFSET_BEGINNING
         : whence == SEEK_END ? OFFSET_END : OFFSET_CURRENT;
    fp->_bp = fp->_bend = fp->_buff;
    af->ungot = 0;
    af->writing = 0;
    if (Seek(fp->_unit, off, mode) < 0) {
        errno = EINVAL;
        return -1;
    }
    fp->_flags &= ~_EOF;
    return 0;
}

void rewind(FILE *fp)
{
    fseek(fp, 0L, SEEK_SET);
    fp->_flags &= ~(_IOERR | _EOF);
}

int fgetpos(FILE *fp, fpos_t *pos)
{
    return (*pos = ftell(fp)) < 0 ? -1 : 0;
}

int fsetpos(FILE *fp, const fpos_t *pos)
{
    return fseek(fp, *pos, SEEK_SET);
}
