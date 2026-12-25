/*
 * errno.h - AC standard C header.  The codes are cclib.library's, so
 * one header serves ac.lib and cclib (-cclib).
 */
#ifndef ERRNO_H
#define ERRNO_H 1

extern int errno;

#define ENOENT      1
#define EBADF       2
#define ENOMEM      3
#define EEXIST      4
#define EINVAL      5
#define EMFILE      6
#define ENOTTY      7
#define EACCES      8
#define ERANGE      9
#define EDOM        10
#define EINTR       11
#define EBUSY       12
#define EAGAIN      13
#define ESRCH       14
#define EDEADLK     15
#define ETIMEDOUT   16
#define ENOSYS      17
#define EPERM       18
#define EOVERFLOW   19
#define EILSEQ      20
#define EIO         21          /* ac.lib: a dos.library error */
#define ENOSPC      22
#define EROFS       23
#define ENOTDIR     24
#define EISDIR      25
/* POSIX codes cclib.library does not have */
#define EPIPE       26
#define ESPIPE      27
#define EXDEV       28
#define ENOTEMPTY   29
#define ENAMETOOLONG 30
#define ECHILD      31
#define E2BIG       32
#define ENXIO       33
#define ENODEV      34
#define EFAULT      35
#define EFBIG       36
#define ENFILE      37
#define EMLINK      38
#define ENOEXEC     39
#define ETXTBSY     40
#define ENOTSUP     41
#define ECANCELED   42
#define EWOULDBLOCK EAGAIN
#define EOPNOTSUPP  ENOTSUP

#endif /* ERRNO_H */
