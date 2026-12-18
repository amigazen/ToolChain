/*
 * aclib/fileio.c - the stdio core: standard streams, buffers, getc/putc,
 * fflush, setvbuf, fclose.
 *
 * _bp.._bend is the unread data while reading and the free buffer space
 * while writing (fully buffered).  Line-buffered and unbuffered output
 * keeps _bend == _bp, so every byte takes the slow path that flushes.
 * The standard streams find their dos.library handles on first use.
 */
#include "aclib.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>

#undef getc
#undef putc
#undef fgetc
#undef fputc
#undef getchar
#undef putchar

static struct __acfile s_in = { { 0 }, NULL, __ACF_READ, 0 };
static struct __acfile s_out = { { 0 }, NULL, __ACF_WRITE, 0 };
static struct __acfile s_err = { { 0 }, NULL, __ACF_WRITE, _IONBF };

FILE *stdin = &s_in.f;
FILE *stdout = &s_out.f;
FILE *stderr = &s_err.f;

struct __acfile *__ac_files;

static void stdio_exit(void);

/* Ctrl-C: SAS/C-style "*** Break", through signal(SIGINT, ...) */
static void chkabort(void)
{
    if (SetSignal(0L, 0L) & SIGBREAKF_CTRL_C) {
        SetSignal(0L, SIGBREAKF_CTRL_C);
        raise(SIGINT);
    }
}

static int setbuffer(struct __acfile *af)
{
    FILE           *fp = &af->f;
    long            n;

    if (af->bufmode == _IONBF) {
        fp->_buff = &fp->_bytbuf;
        fp->_buflen = 1;
    }
    else if (fp->_buff == NULL) {
        n = BUFSIZ;
        fp->_buff = (char *) malloc((size_t) n);
        if (fp->_buff == NULL) {
            fp->_buff = &fp->_bytbuf;
            fp->_buflen = 1;
            af->bufmode = _IONBF;
        }
        else {
            fp->_buflen = (short) n;
            af->mode |= __ACF_OWNBUF;
        }
    }
    fp->_bp = fp->_bend = fp->_buff;
    fp->_flags |= _ALLBUF;
    return 0;
}

/* A stream's first use: the standard streams get their handles here. */
static int start(FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;
    long            fh;

    if (!(fp->_flags & _BUSY)) {
        if (fp == stdin || fp == stdout || fp == stderr) {
            if (fp == stdin)
                fh = Input();
            else if (fp == stdout)
                fh = Output();
            else {
                fh = *(long *) ((char *) FindTask(NULL) + PR_CES);
                if (fh == 0)
                    fh = Output();
            }
            fp->_unit = fh;
            if (af->bufmode == 0)
                af->bufmode = fh != 0 && IsInteractive(fh) ? _IOLBF : _IOFBF;
            if (af->bufmode != _IOFBF)
                af->mode |= __ACF_TTY;
            fp->_flags |= _BUSY;
            af->next = __ac_files;
            __ac_files = af;
            __ac_stdio_exit = stdio_exit;
        }
        else
            return -1;
    }
    if (!(fp->_flags & _ALLBUF))
        setbuffer(af);
    return 0;
}

/* Write out what is buffered.  0, or EOF on an error. */
int __ac_flush(FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;
    long            n;

    if (!af->writing)
        return 0;
    chkabort();
    n = fp->_bp - fp->_buff;
    fp->_bp = fp->_bend = fp->_buff;
    if (n > 0 && Write(fp->_unit, fp->_buff, n) != n) {
        fp->_flags |= _IOERR;
        __ac_set_errno_dos();
        return EOF;
    }
    return 0;
}

/* Switch a stream to writing; 0, or EOF if it cannot be written. */
static int to_write(struct __acfile *af)
{
    FILE           *fp = &af->f;

    if (start(fp) < 0 || !(af->mode & __ACF_WRITE)) {
        fp->_flags |= _IOERR;
        errno = EBADF;
        return EOF;
    }
    if (!af->writing) {
        /* unread input: put the file position back where the reader is */
        if (fp->_bend > fp->_bp)
            Seek(fp->_unit, (long) (fp->_bp - fp->_bend), OFFSET_CURRENT);
        af->ungot = 0;
        af->writing = 1;
        fp->_bp = fp->_bend = fp->_buff;
        if (af->mode & __ACF_APPEND)
            Seek(fp->_unit, 0L, OFFSET_END);
    }
    if (af->bufmode == _IOFBF && fp->_bend == fp->_bp && fp->_bp == fp->_buff)
        fp->_bend = fp->_buff + fp->_buflen;
    return 0;
}

static int putslow(int c, FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;

    if (to_write(af) < 0)
        return EOF;
    if (fp->_bp >= fp->_buff + fp->_buflen && __ac_flush(fp) < 0)
        return EOF;
    af->writing = 1;
    *fp->_bp++ = (char) c;
    if (af->bufmode == _IOFBF)
        fp->_bend = fp->_buff + fp->_buflen;
    else {
        fp->_bend = fp->_bp;
        if (af->bufmode == _IONBF || c == '\n'
            || fp->_bp >= fp->_buff + fp->_buflen)
            if (__ac_flush(fp) < 0)
                return EOF;
    }
    return (unsigned char) c;
}

int putc(int c, FILE *fp)
{
    if (fp->_bp < fp->_bend && ((struct __acfile *) fp)->writing)
        return (unsigned char) (*fp->_bp++ = (char) c);
    return putslow(c, fp);
}

int fputc(int c, FILE *fp)
{
    return putc(c, fp);
}

int putchar(int c)
{
    return putc(c, stdout);
}

/*
 * Refill the buffer: the next byte, or EOF.  Reading from the console
 * first flushes stdout, so a prompt without a newline shows.
 */
int __ac_fill(FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;
    long            n;

    chkabort();
    if (start(fp) < 0 || !(af->mode & __ACF_READ)) {
        fp->_flags |= _IOERR;
        errno = EBADF;
        return EOF;
    }
    if (af->writing) {
        if (__ac_flush(fp) < 0)
            return EOF;
        af->writing = 0;
    }
    if (af->ungot) {
        af->ungot = 0;
        return (unsigned char) fp->_bytbuf;
    }
    if (fp->_flags & _EOF)
        return EOF;
    if ((af->mode & __ACF_TTY) || fp == stdin)
        if (((struct __acfile *) stdout)->writing)
            __ac_flush(stdout);
    n = Read(fp->_unit, fp->_buff, (long) fp->_buflen);
    if (n <= 0) {
        fp->_bp = fp->_bend = fp->_buff;
        if (n < 0) {
            fp->_flags |= _IOERR;
            __ac_set_errno_dos();
        }
        else
            fp->_flags |= _EOF;
        return EOF;
    }
    fp->_bp = fp->_buff + 1;
    fp->_bend = fp->_buff + n;
    return (unsigned char) fp->_buff[0];
}

int getc(FILE *fp)
{
    if (fp->_bp < fp->_bend && !((struct __acfile *) fp)->writing
        && !((struct __acfile *) fp)->ungot)
        return (unsigned char) *fp->_bp++;
    return __ac_fill(fp);
}

int fgetc(FILE *fp)
{
    return getc(fp);
}

int getchar(void)
{
    return getc(stdin);
}

/*
 * One byte of push-back.  When it is the byte just read, step back in
 * the buffer; otherwise hold it until the next read.
 */
int ungetc(int c, FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp;

    if (c == EOF || af->writing || af->ungot)
        return EOF;
    fp->_flags &= ~_EOF;
    if (fp->_bp > fp->_buff && fp->_bp[-1] == (char) c) {
        fp->_bp--;
        return (unsigned char) c;
    }
    fp->_bytbuf = (char) c;
    af->ungot = 1;
    /* make getc take the slow path, which hands the byte out */
    return (unsigned char) c;
}

int fflush(FILE *fp)
{
    struct __acfile *af;
    int             r;

    if (fp == NULL) {
        r = 0;
        for (af = __ac_files; af != NULL; af = af->next)
            if (af->writing && __ac_flush(&af->f) < 0)
                r = EOF;
        return r;
    }
    af = (struct __acfile *) fp;
    if (af->writing)
        return __ac_flush(fp);
    /* input: drop what is buffered, leaving the file where the reader is */
    if (fp->_bend > fp->_bp && fp->_unit != 0 && !(af->mode & __ACF_TTY))
        Seek(fp->_unit, (long) (fp->_bp - fp->_bend), OFFSET_CURRENT);
    fp->_bp = fp->_bend = fp->_buff;
    af->ungot = 0;
    return 0;
}

int setvbuf(FILE *fp, char *buf, int mode, size_t size)
{
    struct __acfile *af = (struct __acfile *) fp;

    if (mode != _IOFBF && mode != _IOLBF && mode != _IONBF)
        return -1;
    if (af->writing && __ac_flush(fp) < 0)
        return -1;
    if (af->mode & __ACF_OWNBUF)
        free(fp->_buff);
    af->mode &= ~__ACF_OWNBUF;
    af->bufmode = (unsigned char) mode;
    fp->_buff = NULL;
    fp->_flags &= ~_ALLBUF;
    if (mode != _IONBF && buf != NULL && size > 0) {
        fp->_buff = buf;
        fp->_buflen = (short) (size > 32767 ? 32767 : size);
    }
    fp->_bp = fp->_bend = NULL;
    return 0;
}

void setbuf(FILE *fp, char *buf)
{
    setvbuf(fp, buf, buf != NULL ? _IOFBF : _IONBF, BUFSIZ);
}

/* A stream on an open dos.library handle (fopen, fdopen, tmpfile). */
FILE *__ac_newfile(long fh, int mode)
{
    struct __acfile *af;

    af = (struct __acfile *) calloc(1, sizeof *af);
    if (af == NULL)
        return NULL;
    af->f._unit = fh;
    af->f._flags = _BUSY;
    af->mode = (unsigned char) mode;
    if (fh != 0 && IsInteractive(fh)) {
        af->mode |= __ACF_TTY;
        af->bufmode = _IOLBF;
    }
    else
        af->bufmode = _IOFBF;
    af->next = __ac_files;
    __ac_files = af;
    __ac_stdio_exit = stdio_exit;
    return &af->f;
}

int fclose(FILE *fp)
{
    struct __acfile *af = (struct __acfile *) fp, **pp;
    int             r;

    if (fp == NULL || !(fp->_flags & _BUSY))
        return EOF;
    r = 0;
    if (af->writing && __ac_flush(fp) < 0)
        r = EOF;
    for (pp = &__ac_files; *pp != NULL; pp = &(*pp)->next)
        if (*pp == af) {
            *pp = af->next;
            break;
        }
    if ((af->mode & __ACF_OWNFH) && !Close(fp->_unit))
        r = EOF;
    if (fp->_tmpname != NULL) {
        DeleteFile(fp->_tmpname);
        free(fp->_tmpname);
    }
    if (af->mode & __ACF_OWNBUF)
        free(fp->_buff);
    if (fp == stdin || fp == stdout || fp == stderr) {
        memset(af, 0, sizeof *af);
        fp->_flags = 0;
    }
    else
        free(af);
    return r;
}

/* exit(): flush and close every stream. */
static void stdio_exit(void)
{
    while (__ac_files != NULL)
        fclose(&__ac_files->f);
}
