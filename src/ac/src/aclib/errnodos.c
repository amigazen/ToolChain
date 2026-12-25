/*
 * aclib/errnodos.c - errno, and dos.library errors (IoErr) as errno.
 */
#include "aclib.h"
#include <errno.h>

int errno;

/* IoErr() as errno */
void __ac_set_errno_dos(void)
{
    long            e = IoErr();

    switch (e) {
    case 103: errno = ENOMEM; break;            /* no free store */
    case 202: errno = EBUSY; break;             /* object in use */
    case 203: errno = EEXIST; break;            /* object exists */
    case 204: case 205: errno = ENOENT; break;  /* dir/object not found */
    case 210: case 209: errno = EINVAL; break;  /* bad name, packet */
    case 212: errno = EISDIR; break;            /* object wrong type */
    case 213: case 214: errno = EROFS; break;   /* not validated, protected */
    case 218: errno = ENOENT; break;            /* device not mounted */
    case 221: errno = ENOSPC; break;            /* disk full */
    case 215: errno = EXDEV; break;             /* rename across devices */
    case 216: errno = ENOTEMPTY; break;         /* directory not empty */
    case 121: errno = ENOEXEC; break;           /* file is not executable */
    case 222: case 223: case 224: errno = EACCES; break; /* protected */
    default: errno = EIO; break;
    }
}
