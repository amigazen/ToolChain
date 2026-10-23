/*
 * sys/times.h - process times (Dhrystone dhry.h includes this for TIMES).
 * AC's C library does not implement times(); the declaration is enough
 * for compilation.  Field types are long so this header does not need
 * clock_t from time.h (a second typedef long clock_t is a C89 error).
 */

#ifndef SYS_TIMES_H
#define SYS_TIMES_H

struct tms {
    long tms_utime;
    long tms_stime;
    long tms_cutime;
    long tms_cstime;
};

long times(struct tms *buffer);

#endif /* SYS_TIMES_H */
