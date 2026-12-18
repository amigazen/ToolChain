/* ac.lib test: sscanf, time, setjmp, signal, assert (NDEBUG off). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <setjmp.h>
#include <signal.h>
#include <locale.h>

static jmp_buf jb;
static int depth;
static volatile int got;

static void dive(int n)
{
    depth = n;
    if (n == 5)
        longjmp(jb, n * 10);
    dive(n + 1);
}

static void onsig(int s) { got = s; }

int main(void)
{
    int a, b, n, r;
    unsigned u;
    long l;
    short h;
    char s1[20], s2[20], c3[4];
    float f;
    double d;
    time_t t;
    struct tm tm, *g;
    char buf[100];

    n = sscanf("  12 -34  0x10 077 abc def", "%d %d %x %o %s %3c", &a, &b, &u, &r, s1, c3);
    c3[3] = 0;
    printf("sscanf %d: %d %d %u %d %s [%s]\n", n, a, b, u, r, s1, c3);
    n = sscanf("3.5e2,-0.125;rest", "%f,%lf;%s", &f, &d, s1);
    printf("sscanf %d: %.1f %.3f %s\n", n, f, d, s1);
    n = sscanf("key=value123 tail", "%[a-z]=%[^0-9]%ld%n", s1, s2, &l, &a);
    printf("sscanf %d: %s %s %ld %d\n", n, s1, s2, l, a);
    n = sscanf("70000 x", "%hd %*s", &h);
    printf("sscanf %d: %d\n", n, h);
    n = sscanf("", "%d", &a);
    printf("sscanf empty %d\n", n);
    n = sscanf("abc", "%d", &a);
    printf("sscanf nomatch %d\n", n);
    n = sscanf("100%", "%d%%", &a);
    printf("sscanf pct %d %d\n", n, a);

    t = 1000000000L;
    g = gmtime(&t);
    printf("gmtime %d-%02d-%02d %02d:%02d:%02d wday %d yday %d\n", g->tm_year + 1900,
           g->tm_mon + 1, g->tm_mday, g->tm_hour, g->tm_min, g->tm_sec, g->tm_wday, g->tm_yday);
    printf("asctime %s", asctime(g));
    strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %a %b %j %p %%", g);
    printf("strftime [%s]\n", buf);
    memset(&tm, 0, sizeof tm);
    tm.tm_year = 124;
    tm.tm_mon = 1;
    tm.tm_mday = 29;
    tm.tm_hour = 12;
    t = mktime(&tm);
    printf("mktime %ld wday %d yday %d\n", (long) t, tm.tm_wday, tm.tm_yday);
    tm.tm_mon = 13;
    tm.tm_mday = 35;
    t = mktime(&tm);
    printf("mktime norm %ld %d-%d-%d\n", (long) t, tm.tm_year, tm.tm_mon, tm.tm_mday);
    printf("difftime %.0f\n", difftime((time_t) 100, (time_t) 40));
    printf("time ok %d\n", time(NULL) > 1700000000L);

    r = setjmp(jb);
    if (r == 0)
        dive(1);
    printf("longjmp %d depth %d\n", r, depth);

    signal(SIGTERM, onsig);
    raise(SIGTERM);
    printf("signal %d\n", got == SIGTERM);
    printf("locale %s\n", setlocale(LC_ALL, "C"));
    return 7;
}
