/*
 * aclib/time.c - time, clock, difftime, gmtime, localtime, mktime.
 *
 * time_t counts seconds from 1970-01-01 (AmigaDOS days start at
 * 1978-01-01, 2922 days later).  The Amiga clock keeps local time with
 * no time zone, so localtime() and gmtime() agree.  clock() counts
 * ticks (1/50 s) from its first call.
 */
#include "aclib.h"
#include <time.h>

#define EPOCH_DIFF  252460800L      /* 1970 to 1978 in seconds */

time_t time(time_t *t)
{
    long            ds[3];
    time_t          now;

    DateStamp(ds);
    now = ds[0] * 86400L + ds[1] * 60L + ds[2] / 50 + EPOCH_DIFF;
    if (t != NULL)
        *t = now;
    return now;
}

clock_t clock(void)
{
    static long     start;
    static int      started;
    long            ds[3], now;

    DateStamp(ds);
    now = (ds[0] * 1440L + ds[1]) * 3000L + ds[2];
    if (!started) {
        start = now;
        started = 1;
    }
    return now - start;
}

double difftime(time_t t1, time_t t0)
{
    return (double) (t1 - t0);
}

int timespec_get(struct timespec *ts, int base)
{
    long            ds[3];

    if (base != TIME_UTC)
        return 0;
    DateStamp(ds);
    ts->tv_sec = ds[0] * 86400L + ds[1] * 60L + ds[2] / 50 + EPOCH_DIFF;
    ts->tv_nsec = ds[2] % 50 * 20000000L;
    return base;
}

static int leap(long y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static const short mdays[2][13] = {
    { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 },
    { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366 }
};

struct tm *gmtime(const time_t *tp)
{
    static struct tm tm;
    long            t, days, y, yd;
    int             l, m;

    t = *tp;
    days = t / 86400L;
    t %= 86400L;
    if (t < 0) {
        t += 86400L;
        days--;
    }
    tm.tm_hour = (int) (t / 3600);
    tm.tm_min = (int) (t / 60 % 60);
    tm.tm_sec = (int) (t % 60);
    tm.tm_wday = (int) ((days % 7 + 11) % 7);   /* 1970-01-01: Thursday */
    y = 1970;
    for (;;) {
        yd = leap(y) ? 366 : 365;
        if (days >= 0 && days < yd)
            break;
        if (days < 0) {
            y--;
            days += leap(y) ? 366 : 365;
        }
        else {
            days -= yd;
            y++;
        }
    }
    tm.tm_year = (int) (y - 1900);
    tm.tm_yday = (int) days;
    l = leap(y);
    for (m = 1; days >= mdays[l][m]; m++)
        ;
    tm.tm_mon = m - 1;
    tm.tm_mday = (int) (days - mdays[l][m - 1] + 1);
    tm.tm_isdst = 0;
    return &tm;
}

struct tm *localtime(const time_t *tp)
{
    return gmtime(tp);
}

/* Normalises *tm (fields out of range carry over) and fills wday/yday. */
time_t mktime(struct tm *tm)
{
    long            y, m, days, t;

    m = tm->tm_mon;
    y = tm->tm_year + 1900L + m / 12;
    m %= 12;
    if (m < 0) {
        m += 12;
        y--;
    }
    /* days from 1970 to 1 January of year y */
    days = (y - 1970) * 365L + ((y - 1969) / 4) - ((y - 1901) / 100)
         + ((y - 1601) / 400);
    days += mdays[leap(y)][m] + tm->tm_mday - 1;
    t = days * 86400L + tm->tm_hour * 3600L + tm->tm_min * 60L + tm->tm_sec;
    *tm = *gmtime(&t);
    return t;
}
