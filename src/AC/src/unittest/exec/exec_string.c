/*
 * exec_string.c - crt/ac_string.s (the memcpy / memmove / memset / strcpy /
 * strcmp / strlen helpers AC calls instead of cclib.library), and AC's
 * expansion of those calls.  Each test checks against a plain byte loop
 * and returns 0, or a code saying what went wrong.
 */
typedef unsigned long size_t;

void *__ac_memcpy(void *, const void *, size_t);
void *__ac_memmove(void *, const void *, size_t);
void *__ac_memset(void *, int, size_t);
char *__ac_strcpy(char *, const char *);
int __ac_strcmp(const char *, const char *);
size_t __ac_strlen(const char *);

#define BUF 700
static unsigned char sbuf[BUF], dbuf[BUF], ref[BUF];

static void fill(unsigned char *p, long seed)
{
    unsigned long x;
    int i;

    x = (unsigned long) seed * 2654435761UL + 12345UL;
    for (i = 0; i < BUF; i++) {
        x = x * 1103515245UL + 12345UL;
        p[i] = (unsigned char) (x >> 16);
    }
}

static long same(const unsigned char *a, const unsigned char *b)
{
    int i;

    for (i = 0; i < BUF; i++)
        if (a[i] != b[i])
            return 1000 + i;
    return 0;
}

/* memcpy: offsets 0..7, sizes 0..599 */
long t_s_memcpy(long a, long b)
{
    int od, os, i;
    long n;
    void *r;

    od = (int) (a & 7);
    os = (int) ((a >> 3) & 7);
    n = (long) ((unsigned long) b % 600UL);
    fill(sbuf, b);
    fill(dbuf, a);
    fill(ref, a);
    for (i = 0; i < n; i++)
        ref[od + i] = sbuf[os + i];
    r = __ac_memcpy(dbuf + od, sbuf + os, (size_t) n);
    if (r != (void *) (dbuf + od))
        return 1;
    return same(dbuf, ref);
}

/* memmove within one buffer, both directions and overlapping */
long t_s_memmove(long a, long b)
{
    int od, os, i;
    long n;
    void *r;

    od = (int) ((a & 0x7fffffffL) % 80);
    os = (int) (((a >> 8) & 0x7fffffffL) % 80);
    n = (long) ((unsigned long) b % 600UL);
    fill(dbuf, b);
    fill(ref, b);
    for (i = 0; i < n; i++)
        sbuf[i] = ref[os + i];
    for (i = 0; i < n; i++)
        ref[od + i] = sbuf[i];
    r = __ac_memmove(dbuf + od, dbuf + os, (size_t) n);
    if (r != (void *) (dbuf + od))
        return 1;
    return same(dbuf, ref);
}

/* memset: offsets 0..7, sizes 0..599, any byte value */
long t_s_memset(long a, long b)
{
    int od, i, c;
    long n;
    void *r;

    od = (int) (a & 7);
    c = (int) (a >> 3);
    n = (long) ((unsigned long) b % 600UL);
    fill(dbuf, b);
    fill(ref, b);
    for (i = 0; i < n; i++)
        ref[od + i] = (unsigned char) c;
    r = __ac_memset(dbuf + od, c, (size_t) n);
    if (r != (void *) (dbuf + od))
        return 1;
    return same(dbuf, ref);
}

/* strcpy and strlen: a string of length b%300 at offsets 0..7 */
long t_s_strcpy(long a, long b)
{
    int od, os, i;
    long n;
    char *r;

    od = (int) (a & 7);
    os = (int) ((a >> 3) & 7);
    n = (long) ((unsigned long) b % 300UL);
    fill(sbuf, b);
    for (i = 0; i < n; i++)
        if (sbuf[os + i] == 0)
            sbuf[os + i] = 1;
    sbuf[os + n] = 0;
    fill(dbuf, a);
    fill(ref, a);
    for (i = 0; i <= n; i++)
        ref[od + i] = sbuf[os + i];
    if (__ac_strlen((char *) sbuf + os) != (size_t) n)
        return 2;
    r = __ac_strcpy((char *) dbuf + od, (char *) sbuf + os);
    if (r != (char *) dbuf + od)
        return 1;
    return same(dbuf, ref);
}

/* strcmp: equal prefix of b%50 bytes, then bytes from a (sign only) */
long t_s_strcmp(long a, long b)
{
    int i, k;
    int want, got;
    unsigned char x, y;

    k = (int) ((long) ((unsigned long) b % 50UL));
    for (i = 0; i < k; i++)
        sbuf[i] = dbuf[i] = (unsigned char) ('A' + i % 26);
    x = (unsigned char) a;
    y = (unsigned char) (a >> 8);
    if ((a >> 16) & 1)
        y = x;
    sbuf[k] = x;
    dbuf[k] = y;
    sbuf[k + 1] = 0;
    dbuf[k + 1] = 0;
    if (x == 0 || x == y)
        want = (x == y) ? 0 : (x < y ? -1 : 1);
    else
        want = x < y ? -1 : 1;
    if (x == 0 && y == 0)
        want = 0;
    got = __ac_strcmp((char *) sbuf, (char *) dbuf);
    got = got < 0 ? -1 : (got > 0 ? 1 : 0);
    return got == want ? 0 : 10 + got;
}

/*
 * Plain calls that AC rewrites: a variable-size memcpy / memmove / memset
 * goes to the helpers above, strcpy from a literal becomes a copy of the
 * literal's bytes.
 */
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
char *strcpy(char *, const char *);
int strcmp(const char *, const char *);
size_t strlen(const char *);

long t_x_memcpy(long a, long b)
{
    int od, os, i;
    long n;

    od = (int) (a & 7);
    os = (int) ((a >> 3) & 7);
    n = (long) ((unsigned long) b % 600UL);
    fill(sbuf, b);
    fill(dbuf, a);
    fill(ref, a);
    for (i = 0; i < n; i++)
        ref[od + i] = sbuf[os + i];
    if (memcpy(dbuf + od, sbuf + os, (size_t) n) != (void *) (dbuf + od))
        return 1;
    return same(dbuf, ref);
}

long t_x_memmove(long a, long b)
{
    int od, os, i;
    long n;

    od = (int) ((a & 0x7fffffffL) % 80);
    os = (int) (((a >> 8) & 0x7fffffffL) % 80);
    n = (long) ((unsigned long) b % 600UL);
    fill(dbuf, b);
    fill(ref, b);
    for (i = 0; i < n; i++)
        sbuf[i] = ref[os + i];
    for (i = 0; i < n; i++)
        ref[od + i] = sbuf[i];
    memmove(dbuf + od, dbuf + os, (size_t) n);
    return same(dbuf, ref);
}

long t_x_memset(long a, long b)
{
    int od, i;
    long n;

    od = (int) (a & 7);
    n = (long) ((unsigned long) b % 600UL);
    fill(dbuf, b);
    fill(ref, b);
    for (i = 0; i < n; i++)
        ref[od + i] = (unsigned char) (a >> 3);
    memset(dbuf + od, (int) (a >> 3), (size_t) n);
    return same(dbuf, ref);
}

static const char lit31[] = "DHRYSTONE PROGRAM, 1'ST STRING";

/* strcpy of literals into even, odd and local destinations */
long t_x_strcpy_lit(long a, long b)
{
    char loc[40];
    int od, i;

    od = (int) (a & 7);
    fill(dbuf, b);
    fill(ref, b);
    for (i = 0; i < 31; i++)
        ref[od + i] = (unsigned char) lit31[i];
    strcpy((char *) dbuf + od, "DHRYSTONE PROGRAM, 1'ST STRING");
    if (same(dbuf, ref) != 0)
        return 1;
    strcpy(loc, "DHRYSTONE PROGRAM, 2'ND STRING");
    if (strcmp(loc, "DHRYSTONE PROGRAM, 2'ND STRING") != 0)
        return 2;
    if (strlen(loc) != 30)
        return 3;
    strcpy(loc + 1, "x");
    if (loc[0] != 'D' || loc[1] != 'x' || loc[2] != 0 || loc[3] != 'Y')
        return 4;
    if (strcmp(loc, "Dx") != 0 || strcmp(loc, "Dy") >= 0 || strcmp("Dz", loc) <= 0)
        return 5;
    return 0;
}
