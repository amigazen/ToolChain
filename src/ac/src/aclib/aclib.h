/*
 * aclib.h - private header for ac.lib, AC's small static C library.
 *
 * ac.lib is built by AC only, for programs built by AC.  It needs no NDK
 * headers: the few exec and dos.library calls it makes are declared here
 * with SAS/C-style libcall pragmas (register arguments, no stubs).
 */
#ifndef ACLIB_H
#define ACLIB_H

#include <stddef.h>
#include <stdio.h>

struct Library;

extern struct Library *SysBase;
extern struct Library *DOSBase;

/* exec.library */
void *AllocMem(unsigned long size, unsigned long flags);
void FreeMem(void *p, unsigned long size);
void *FindTask(char *name);
unsigned long SetSignal(unsigned long newsig, unsigned long mask);
void *GetMsg(void *port);
void ReplyMsg(void *msg);
void *WaitPort(void *port);
void Forbid(void);
void CloseLibrary(struct Library *lib);
struct Library *OpenLibrary(char *name, unsigned long version);
void CopyMem(void *from, void *to, unsigned long n);
void *CreatePool(unsigned long flags, unsigned long puddle, unsigned long thresh);
void DeletePool(void *pool);
void *AllocPooled(void *pool, unsigned long size);
void FreePooled(void *pool, void *p, unsigned long size);
#pragma libcall SysBase AllocMem c6 1002
#pragma libcall SysBase FreeMem d2 0902
#pragma libcall SysBase FindTask 126 901
#pragma libcall SysBase SetSignal 132 1002
#pragma libcall SysBase GetMsg 174 801
#pragma libcall SysBase ReplyMsg 17a 901
#pragma libcall SysBase WaitPort 180 801
#pragma libcall SysBase Forbid 84 00
#pragma libcall SysBase CloseLibrary 19e 901
#pragma libcall SysBase OpenLibrary 228 0902
#pragma libcall SysBase CopyMem 270 09803
#pragma libcall SysBase CreatePool 2b8 21003
#pragma libcall SysBase DeletePool 2be 801
#pragma libcall SysBase AllocPooled 2c4 0802
#pragma libcall SysBase FreePooled 2ca 09803

/* dos.library */
long Open(char *name, long mode);
long Close(long fh);
long Read(long fh, void *buf, long len);
long Write(long fh, void *buf, long len);
long Input(void);
long Output(void);
long Seek(long fh, long pos, long mode);
long DeleteFile(char *name);
long Rename(char *from, char *to);
long IoErr(void);
long *DateStamp(long *ds);
long IsInteractive(long fh);
long SystemTagList(char *cmd, void *tags);
long GetVar(char *name, char *buf, long size, long flags);
#pragma libcall DOSBase Open 1e 2102
#pragma libcall DOSBase Close 24 101
#pragma libcall DOSBase Read 2a 32103
#pragma libcall DOSBase Write 30 32103
#pragma libcall DOSBase Input 36 00
#pragma libcall DOSBase Output 3c 00
#pragma libcall DOSBase Seek 42 32103
#pragma libcall DOSBase DeleteFile 48 101
#pragma libcall DOSBase Rename 4e 2102
#pragma libcall DOSBase IoErr 84 00
#pragma libcall DOSBase DateStamp c0 101
#pragma libcall DOSBase IsInteractive d8 101
#pragma libcall DOSBase SystemTagList 25e 2102
#pragma libcall DOSBase GetVar 38a 432104

#define MODE_OLDFILE    1005
#define MODE_NEWFILE    1006
#define MODE_READWRITE  1004
#define OFFSET_BEGINNING (-1)
#define OFFSET_CURRENT  0
#define OFFSET_END      1
#define MEMF_CLEAR      0x10000L
#define SIGBREAKF_CTRL_C 0x1000L

/* Process fields the startup code reads (dos/dosextens.h offsets). */
#define PR_MSGPORT      92
#define PR_CIS          156
#define PR_COS          160
#define PR_CLI          172
#define PR_CES          224
#define CLI_COMMANDNAME 16

/*
 * The stream behind each FILE.  The public FILE (stdio.h) comes first,
 * laid out as cclib.library's FILE, so one header set serves both
 * runtimes.  The rest is ac.lib's own.
 */
struct __acfile {
    FILE            f;
    struct __acfile *next;      /* all open streams, for exit */
    unsigned char   mode;       /* __ACF_ flags below */
    unsigned char   bufmode;    /* _IOFBF, _IOLBF or _IONBF */
    unsigned char   writing;    /* last operation was a write */
    unsigned char   ungot;      /* ungetc() byte held in f._bytbuf */
};
#define __ACF_READ      0x01
#define __ACF_WRITE     0x02
#define __ACF_APPEND    0x04
#define __ACF_OWNFH     0x08    /* fclose closes the dos handle */
#define __ACF_OWNBUF    0x10    /* buffer from malloc */
#define __ACF_TTY       0x20

extern struct __acfile *__ac_files;
extern void (*__ac_stdio_exit)(void);
int __ac_flush(FILE *fp);
int __ac_fill(FILE *fp);
FILE *__ac_newfile(long fh, int mode);

/* Formatted output: one engine for every printf. */
typedef int (*__ac_putfn)(void *arg, const char *s, int n);
int __ac_vformat(__ac_putfn put, void *arg, const char *fmt, char *ap);
#define __F_MINUS   0x01
#define __F_PLUS    0x02
#define __F_SPACE   0x04
#define __F_ALT     0x08
#define __F_ZERO    0x10
/* sign or 0x, leading zeros, body, padded to width; returns the count */
int __ac_fmtemit(__ac_putfn put, void *arg, int flags, int width,
                 const char *pfx, int pfxlen, int zeros,
                 const char *body, int len);
/* %e %f %g %a: in its own unit, which uses the IEEE libraries */
int __ac_fmtflt(__ac_putfn put, void *arg, double v, int conv,
                int flags, int width, int prec);

/* Formatted input: one engine for every scanf. */
typedef int (*__ac_getfn)(void *arg);     /* next byte or -1 */
typedef void (*__ac_ungetfn)(void *arg, int c);
int __ac_vscan(__ac_getfn get, __ac_ungetfn unget, void *arg,
               const char *fmt, char *ap);

void __ac_set_errno_dos(void);

/* exit(): the runtime's own clean-up, run after the atexit functions */
extern void (*__ac_mem_exit)(void);
void __ac_final(int rc);            /* startup: close down and return */
void __ac_unwind(int rc);           /* c.o: back to the caller of the program */

#endif /* ACLIB_H */
