/*
 * ErrRexx.h - ERRORREXX support (diagnostics to the acmsg message browser).
 *
 * With the ERRORREXX option (the SAS/C option of the same name) AC sends
 * every diagnostic to a message browser: acmsg, which is AC's own and is
 * built from github/TCC/src/acmsg, or SAS/C's scmsg if that is installed
 * instead.  The browser listens on the ARexx port SC_SCMSG, so editors,
 * IDEs and debuggers that talk to it (TurboText, CygnusEd, GoldED, SE,
 * CodeProbe, ...) can step through AC's errors and warnings just as they
 * do for sc.  The messages are still printed on the console as well.
 *
 * The message numbers are AC's own (see errrexx_message below).
 *
 * The implementation (ErrRexx.c) needs AmigaOS: rexxsyslib.library and the
 * SC_SCMSG port.  It is part of the Amiga build only.  The POSIX host build
 * accepts the option, so that one set of options serves both builds, and
 * ignores it: every call below then compiles to nothing.
 *
 * Callers must test errrexx_active() before building message text, so that
 * a compile without ERRORREXX does no extra work.
 */

#ifndef AC_ERRREXX_H
#define AC_ERRREXX_H

#include "host_posix.h"

#if defined(AC_HOST_POSIX)

#define errrexx_set(on)                         ((void)0)
#define errrexx_active()                        0
#define errrexx_begin(primary)                  ((void)0)
#define errrexx_message(is_error, errnum, file, line, text)     ((void)0)
#define errrexx_end()                           ((void)0)

#else

/* ERRORREXX (on = 1) or NOERRORREXX (on = 0); the default is off. */
extern void errrexx_set(int on);

/* Nonzero when diagnostics are to be sent: requested, and not given up. */
extern int  errrexx_active(void);

/*
 * A compilation of the file named primary (as on the command line) starts:
 * if scmsg is already running its old messages for the file are cleared
 * (the "newbld" command).  scmsg is not started until the first message.
 */
extern void errrexx_begin(char *primary);

/*
 * Report one diagnostic: is_error is 1 for an error and 0 for a warning,
 * errnum is AC's message number, file and line say where (file as AC
 * knows it, possibly a header; a line below 1 is sent as 1), and text is
 * the message without file or line.
 *
 * AC's message number is the number of its error class plus one: the
 * ERR_* codes of C.h (ERR_SYNTAX is 0, ERR_STATICASSERT is 30) become
 * 1 .. 31.  #error is sent as ERR_PREPROC + 1 and a file that can't be
 * opened as ERR_CANTOPEN + 1; a diagnostic with no class (a #warning line,
 * "repeated error, aborting") has number 0, which the browser shows as no
 * number.  These are AC's numbers, not SAS/C's.
 */
extern void errrexx_message(int is_error, long errnum, char *file, int line,
                            char *text);

/* Close rexxsyslib.library and the reply port; registered with atexit(). */
extern void errrexx_end(void);

#endif /* AC_HOST_POSIX */

#endif /* AC_ERRREXX_H */
