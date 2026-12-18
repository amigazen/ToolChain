/*
 * aclib/errno.c - strerror, perror.
 */
#include "aclib.h"
#include <errno.h>
#include <string.h>

static const char *const msg[] = {
    "No error",
    "No such file or directory",        /* ENOENT */
    "Bad file number",                  /* EBADF */
    "Not enough memory",                /* ENOMEM */
    "File exists",                      /* EEXIST */
    "Invalid argument",                 /* EINVAL */
    "Too many open files",              /* EMFILE */
    "Not a console",                    /* ENOTTY */
    "Permission denied",                /* EACCES */
    "Result out of range",              /* ERANGE */
    "Argument out of domain",           /* EDOM */
    "Interrupted",                      /* EINTR */
    "Object in use",                    /* EBUSY */
    "Try again",                        /* EAGAIN */
    "No such process",                  /* ESRCH */
    "Deadlock",                         /* EDEADLK */
    "Timed out",                        /* ETIMEDOUT */
    "Not supported",                    /* ENOSYS */
    "Not permitted",                    /* EPERM */
    "Value too large",                  /* EOVERFLOW */
    "Illegal byte sequence",            /* EILSEQ */
    "Input/output error",               /* EIO */
    "Disk full",                        /* ENOSPC */
    "Disk write-protected",             /* EROFS */
    "Not a directory",                  /* ENOTDIR */
    "Is a directory"                    /* EISDIR */
};

char *strerror(int e)
{
    if (e < 0 || e >= (int) (sizeof msg / sizeof msg[0]))
        return "Unknown error";
    return (char *) msg[e];
}

void perror(const char *s)
{
    if (s != NULL && *s != '\0') {
        fputs(s, stderr);
        fputs(": ", stderr);
    }
    fputs(strerror(errno), stderr);
    fputs("\n", stderr);
}

