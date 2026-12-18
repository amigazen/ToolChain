/*
 * time.h - AC standard C header.
 *
 * ac.lib: the ISO struct tm (int fields), clock() in 1/50 s ticks.
 * cclib (-cclib): its struct tm from <libraries/cclib.h>, clock() in
 * seconds.  time_t counts seconds from 1970 in both.
 */
#ifndef TIME_H
#define TIME_H 1

#include <stddef.h>

#ifndef __TIME_T
#define __TIME_T 1
typedef long time_t;
#endif
#ifndef __CLOCK_T
#define __CLOCK_T 1
typedef long clock_t;
#endif

#ifdef __CCLIB__
#define CLOCKS_PER_SEC  1
#define CLK_TCK         1
#ifndef PROTO_CCLIB_H
#include <proto/cclib.h>
#endif
#else
#define CLOCKS_PER_SEC  50
#define CLK_TCK         50

#ifndef CCLIB_TM_TYPE
#define CCLIB_TM_TYPE 1
struct tm {
    int tm_sec;     /* 0..60 */
    int tm_min;     /* 0..59 */
    int tm_hour;    /* 0..23 */
    int tm_mday;    /* 1..31 */
    int tm_mon;     /* 0..11 */
    int tm_year;    /* years since 1900 */
    int tm_wday;    /* 0..6, Sunday 0 */
    int tm_yday;    /* 0..365 */
    int tm_isdst;
};
#endif
#ifndef CCLIB_TIMESPEC_TYPE
#define CCLIB_TIMESPEC_TYPE 1
struct timespec {
    time_t tv_sec;
    long tv_nsec;
};
#endif
#define TIME_UTC 1

clock_t clock(void);
time_t time(time_t *t);
double difftime(time_t t1, time_t t0);
time_t mktime(struct tm *tm);
struct tm *gmtime(const time_t *t);
struct tm *localtime(const time_t *t);
char *asctime(const struct tm *tm);
char *ctime(const time_t *t);
size_t strftime(char *s, size_t max, const char *fmt, const struct tm *tm);
int timespec_get(struct timespec *ts, int base);
#endif /* __CCLIB__ */

#endif /* TIME_H */
