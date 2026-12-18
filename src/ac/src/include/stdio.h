/*
 * stdio.h - AC standard C header.
 *
 * One header for both runtimes.  FILE is laid out as cclib.library's, so
 * the macros below work on either; with -cclib (__CCLIB__) the functions
 * come from cclib.library through <proto/cclib.h>, otherwise from ac.lib.
 */
#ifndef STDIO_H
#define STDIO_H 1

#include <stddef.h>
#include <stdarg.h>

#ifndef CCLIB_FILE_TYPE
#define CCLIB_FILE_TYPE 1
typedef struct
{
    long _unit;                 /* dos.library file handle */
    char *_bp;                  /* next byte in the buffer */
    char *_bend;                /* end of the bytes read / buffer space */
    char *_buff;                /* the buffer */
    char _flags;                /* _BUSY ... below */
    char _bytbuf;               /* one-byte buffer (unbuffered streams) */
    short _buflen;
    char *_tmpname;             /* tmpfile(): removed on fclose */
} FILE;
#endif

#ifndef __FPOS_T
#define __FPOS_T 1
typedef long fpos_t;
#endif

#define EOF             (-1)
#define BUFSIZ          1024
#define FOPEN_MAX       20
#define FILENAME_MAX    107
#define L_tmpnam        30
#define TMP_MAX         32767

#define _BUSY           (1<<0)
#define _ALLBUF         (1<<1)
#define _DIRTY          (1<<2)
#define _EOF            (1<<3)
#define _IOERR          (1<<4)
#define _TEMP           (1<<5)

#define _IOFBF          1
#define _IOLBF          2
#define _IONBF          3

#define SEEK_SET        0
#define SEEK_CUR        1
#define SEEK_END        2

extern FILE *stdin, *stdout, *stderr;

#ifdef __CCLIB__
#ifndef PROTO_CCLIB_H
#include <proto/cclib.h>
#endif
#else
FILE *fopen(const char *name, const char *mode);
FILE *freopen(const char *name, const char *mode, FILE *fp);
FILE *fdopen(long fh, const char *mode);
int fclose(FILE *fp);
int fflush(FILE *fp);
void setbuf(FILE *fp, char *buf);
int setvbuf(FILE *fp, char *buf, int mode, size_t size);
size_t fread(void *p, size_t size, size_t n, FILE *fp);
size_t fwrite(const void *p, size_t size, size_t n, FILE *fp);
int fgetc(FILE *fp);
int getc(FILE *fp);
int getchar(void);
int fputc(int c, FILE *fp);
int putc(int c, FILE *fp);
int putchar(int c);
int ungetc(int c, FILE *fp);
char *fgets(char *s, int n, FILE *fp);
int fputs(const char *s, FILE *fp);
int puts(const char *s);
int fseek(FILE *fp, long off, int whence);
long ftell(FILE *fp);
void rewind(FILE *fp);
int fgetpos(FILE *fp, fpos_t *pos);
int fsetpos(FILE *fp, const fpos_t *pos);
void clearerr(FILE *fp);
int feof(FILE *fp);
int ferror(FILE *fp);
long fileno(FILE *fp);
void perror(const char *s);
int remove(const char *name);
int rename(const char *from, const char *to);
FILE *tmpfile(void);
char *tmpnam(char *s);
int printf(const char *fmt, ...);
int fprintf(FILE *fp, const char *fmt, ...);
int sprintf(char *s, const char *fmt, ...);
int snprintf(char *s, size_t n, const char *fmt, ...);
int vprintf(const char *fmt, va_list ap);
int vfprintf(FILE *fp, const char *fmt, va_list ap);
int vsprintf(char *s, const char *fmt, va_list ap);
int vsnprintf(char *s, size_t n, const char *fmt, va_list ap);
int scanf(const char *fmt, ...);
int fscanf(FILE *fp, const char *fmt, ...);
int sscanf(const char *s, const char *fmt, ...);
int vscanf(const char *fmt, va_list ap);
int vfscanf(FILE *fp, const char *fmt, va_list ap);
int vsscanf(const char *s, const char *fmt, va_list ap);
#endif

/* Macros after the declarations: cclib's LVO pragmas must see the names. */
#ifndef NOMACROS
#define getchar()       getc(stdin)
#define putchar(c)      putc((c), stdout)
#define feof(fp)        (((FILE *)(fp))->_flags & _EOF)
#define ferror(fp)      (((FILE *)(fp))->_flags & _IOERR)
#define clearerr(fp)    ((void)(((FILE *)(fp))->_flags &= ~(_IOERR|_EOF)))
#define fileno(fp)      (((FILE *)(fp))->_unit)
#ifdef __CCLIB__
#define rewind(fp)      ((void)fseek((FILE *)(fp), 0L, SEEK_SET))
#define setbuf(fp, buf) ((void)setvbuf((fp), (buf), (buf) ? _IOFBF : _IONBF, BUFSIZ))
#define fgetc(fp)       ((int)getc(fp))
#define fputc(c, fp)    ((int)putc((int)(c), (fp)))
#endif
#endif

#endif /* STDIO_H */
