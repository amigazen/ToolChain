/*
 * signal.h - AC standard C header.  ac.lib raises SIGINT for Ctrl-C when
 * the program calls __chkabort() or does stdio, and SIGABRT on abort().
 */
#ifndef SIGNAL_H
#define SIGNAL_H 1

typedef int sig_atomic_t;

#define SIGABRT 1
#define SIGFPE  2
#define SIGILL  3
#define SIGINT  4
#define SIGSEGV 5
#define SIGTERM 6

#define SIG_DFL ((void (*)(int))0)
#define SIG_ERR ((void (*)(int))-1)
#define SIG_IGN ((void (*)(int))1)

void (*signal(int sig, void (*func)(int)))(int);
int raise(int sig);

#endif /* SIGNAL_H */
