/*
 * aclib/asctime.c - asctime, ctime, strftime ("C" locale).
 */
#include <time.h>
#include <string.h>
#include <stdio.h>

static const char *const wday[7] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
    "Saturday"
};
static const char *const mon[12] = {
    "January", "February", "March", "April", "May", "June", "July",
    "August", "September", "October", "November", "December"
};

char *asctime(const struct tm *tm)
{
    static char     buf[32];

    sprintf(buf, "%.3s %.3s%3d %.2d:%.2d:%.2d %d\n",
            wday[tm->tm_wday % 7], mon[tm->tm_mon % 12], tm->tm_mday,
            tm->tm_hour, tm->tm_min, tm->tm_sec, 1900 + tm->tm_year);
    return buf;
}

char *ctime(const time_t *t)
{
    return asctime(localtime(t));
}

size_t strftime(char *s, size_t max, const char *f, const struct tm *tm)
{
    char            tmp[64];
    const char     *add;
    size_t          n, k;

    n = 0;
    for (; *f != '\0'; f++) {
        if (*f != '%' || f[1] == '\0') {
            tmp[0] = *f;
            tmp[1] = '\0';
            add = tmp;
        }
        else {
            add = tmp;
            switch (*++f) {
            case 'a': sprintf(tmp, "%.3s", wday[tm->tm_wday % 7]); break;
            case 'A': add = wday[tm->tm_wday % 7]; break;
            case 'b': case 'h': sprintf(tmp, "%.3s", mon[tm->tm_mon % 12]); break;
            case 'B': add = mon[tm->tm_mon % 12]; break;
            case 'c':
                sprintf(tmp, "%.3s %.3s %2d %.2d:%.2d:%.2d %d",
                        wday[tm->tm_wday % 7], mon[tm->tm_mon % 12],
                        tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec,
                        1900 + tm->tm_year);
                break;
            case 'C': sprintf(tmp, "%02d", (1900 + tm->tm_year) / 100); break;
            case 'd': sprintf(tmp, "%02d", tm->tm_mday); break;
            case 'D':
                sprintf(tmp, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday,
                        tm->tm_year % 100);
                break;
            case 'e': sprintf(tmp, "%2d", tm->tm_mday); break;
            case 'F':
                sprintf(tmp, "%d-%02d-%02d", 1900 + tm->tm_year,
                        tm->tm_mon + 1, tm->tm_mday);
                break;
            case 'H': sprintf(tmp, "%02d", tm->tm_hour); break;
            case 'I': sprintf(tmp, "%02d", (tm->tm_hour + 11) % 12 + 1); break;
            case 'j': sprintf(tmp, "%03d", tm->tm_yday + 1); break;
            case 'm': sprintf(tmp, "%02d", tm->tm_mon + 1); break;
            case 'M': sprintf(tmp, "%02d", tm->tm_min); break;
            case 'n': add = "\n"; break;
            case 'p': add = tm->tm_hour < 12 ? "AM" : "PM"; break;
            case 'R': sprintf(tmp, "%02d:%02d", tm->tm_hour, tm->tm_min); break;
            case 'S': sprintf(tmp, "%02d", tm->tm_sec); break;
            case 't': add = "\t"; break;
            case 'T': case 'X':
                sprintf(tmp, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min,
                        tm->tm_sec);
                break;
            case 'u': sprintf(tmp, "%d", tm->tm_wday == 0 ? 7 : tm->tm_wday); break;
            case 'w': sprintf(tmp, "%d", tm->tm_wday); break;
            case 'x':
                sprintf(tmp, "%02d/%02d/%02d", tm->tm_mon + 1, tm->tm_mday,
                        tm->tm_year % 100);
                break;
            case 'y': sprintf(tmp, "%02d", tm->tm_year % 100); break;
            case 'Y': sprintf(tmp, "%d", 1900 + tm->tm_year); break;
            case 'z': add = "+0000"; break;
            case 'Z': add = ""; break;
            case '%': add = "%"; break;
            default: tmp[0] = '%'; tmp[1] = *f; tmp[2] = '\0'; break;
            }
        }
        k = strlen(add);
        if (n + k >= max)
            return 0;
        memcpy(s + n, add, k);
        n += k;
    }
    if (n >= max)
        return 0;
    s[n] = '\0';
    return n;
}
