/*
 * aclib/signal.c - signal, raise.  Only raise() (and Ctrl-C through
 * stdio, as SIGINT) delivers signals; the default action for SIGINT
 * prints "***Break" and ends the program with exit(20).
 */
#include "aclib.h"
#include <signal.h>
#include <stdlib.h>

#define NSIG 7

typedef void (*sigfn)(int);

static sigfn handler[NSIG];

sigfn signal(int sig, sigfn fn)
{
    sigfn           old;

    if (sig <= 0 || sig >= NSIG)
        return SIG_ERR;
    old = handler[sig];
    handler[sig] = fn;
    return old;
}

int raise(int sig)
{
    sigfn           fn;
    long            fh;

    if (sig <= 0 || sig >= NSIG)
        return -1;
    fn = handler[sig];
    if (fn == SIG_IGN)
        return 0;
    if (fn == SIG_DFL) {
        if (sig == SIGINT) {
            fh = Output();
            if (fh != 0)
                Write(fh, "***Break\n", 9L);
            exit(20);
        }
        if (sig == SIGABRT)
            return 0;           /* abort() goes on to end the program */
        _Exit(20);
    }
    handler[sig] = SIG_DFL;     /* C: reset before the call */
    (*fn)(sig);
    return 0;
}
