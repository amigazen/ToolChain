/*
 * aclib/fread.c - fread, fwrite: whole blocks go straight to dos.library
 * when the buffer would only be in the way.
 */
#include "aclib.h"
#include <string.h>

#undef getc
#undef putc

size_t fread(void *p, size_t size, size_t n, FILE *fp)
{
    char           *d = (char *) p;
    unsigned long   want, left, k;
    long            got;
    int             c;

    want = (unsigned long) size * n;
    if (want == 0)
        return 0;
    left = want;
    /* what is buffered (and any ungetc byte) first, through getc */
    while (left > 0 && (((struct __acfile *) fp)->ungot
                        || ((struct __acfile *) fp)->writing
                        || !(fp->_flags & _ALLBUF))) {
        if ((c = getc(fp)) == EOF)
            return (want - left) / size;
        *d++ = (char) c;
        left--;
    }
    k = fp->_bend - fp->_bp;
    if (k > left)
        k = left;
    memcpy(d, fp->_bp, k);
    fp->_bp += k;
    d += k;
    left -= k;
    if (left >= (unsigned long) fp->_buflen && !(fp->_flags & _EOF)) {
        got = Read(fp->_unit, d, (long) left);
        if (got < 0) {
            fp->_flags |= _IOERR;
            __ac_set_errno_dos();
            got = 0;
        }
        else if (got == 0)
            fp->_flags |= _EOF;
        d += got;
        left -= got;
    }
    while (left > 0 && (c = getc(fp)) != EOF) {
        *d++ = (char) c;
        left--;
    }
    return (want - left) / size;
}

size_t fwrite(const void *p, size_t size, size_t n, FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;
    const char     *s = (const char *) p;
    unsigned long   want, left, k;
    int             nl;

    want = (unsigned long) size * n;
    if (want == 0)
        return 0;
    /* the first byte through putc: starts the stream, picks the mode */
    if (putc(*s, fp) == EOF)
        return 0;
    s++;
    left = want - 1;
    if (af->bufmode == _IOFBF) {
        k = fp->_bend - fp->_bp;
        if (left <= k) {
            memcpy(fp->_bp, s, left);
            fp->_bp += left;
            return n;
        }
        if (__ac_flush(fp) < 0)
            return 0;
        if (left < (unsigned long) fp->_buflen) {
            memcpy(fp->_bp, s, left);
            fp->_bp += left;
            fp->_bend = fp->_buff + fp->_buflen;
            return n;
        }
    }
    else if (af->bufmode == _IOLBF && left < (unsigned long) (fp->_buff + fp->_buflen - fp->_bp)) {
        nl = memchr(s, '\n', left) != NULL;
        memcpy(fp->_bp, s, left);
        fp->_bp += left;
        fp->_bend = fp->_bp;
        if (nl && __ac_flush(fp) < 0)
            return 0;
        return n;
    }
    else if (__ac_flush(fp) < 0)
        return 0;
    if (left > 0 && Write(fp->_unit, (void *) s, (long) left) != (long) left) {
        fp->_flags |= _IOERR;
        __ac_set_errno_dos();
        return 0;
    }
    return n;
}
