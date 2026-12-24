/*
 * exec_scope.c - identifier scope and switch-label checks (m68krun).
 *
 * Found building ProVector (stylus) with AC:
 *  - a block-scope variable or parameter named like a file-scope typedef
 *    must hide the typedef ("struct IntuiMessage *Msg;" under the NDK's
 *    typedef Msg), also as a later declarator of a list;
 *  - "default:" before an empty-bodied "case 0:" is not a duplicate.
 */

typedef unsigned long *Msg;
typedef float Point;

struct sc_msg {
    long            id;
    long            val;
};

long t_td_local(long x, long y)
{
    struct sc_msg   m;
    struct sc_msg  *Msg;        /* hides typedef Msg */

    Msg = &m;
    Msg->id = x;
    Msg->val = y;
    return Msg->id * 3 + Msg->val;
}

static long td_param(long Point[2])
{
    return Point[0] - Point[1];
}

long t_td_param(long x, long y)
{
    long            a[2];

    a[0] = x;
    a[1] = y;
    return td_param(a);
}

long t_td_list(long x, long y)
{
    long            first[2], Point[2], last;   /* typedef name in a list */

    first[0] = 1;
    Point[0] = x;
    Point[1] = y;
    last = Point[0] + Point[1] * 2;
    return last + first[0];
}

long t_td_block(long x, long y)
{
    Point           f;
    long            r;

    {
        long            Point = x;              /* inner scope only */

        r = Point + y;
    }
    f = (Point) 2;                              /* typedef again */
    return r + (long) f;
}

long t_sw_default_first(long x, long y)
{
    long            r = 0;

    switch (x & 3) {
    default:
        r = 100;
        /* FALLTHROUGH */
    case 0:
    case 1:
        r += 10 + y;
        break;
    case 2:
        r = 7;
        break;
    }
    return r;
}

/* A block holding only a label must not take the statement after it. */
long t_label_block(long x, long y)
{
    long            r = 0;

    if (x & 1) {
L1:     ;
    } else {
        r += 5;
        if (y & 1)
            goto L1;
        r += 7;
    }
    if (x & 2) {
L2:     ;
    }
    r += 100;
    if (r > 1000)
        goto L2;
    return r;
}

/* d = u & ~0x40 was evaluated as a byte and then sign extended. */
long t_logic_widen(long x, long y)
{
    unsigned char   uc[2];
    unsigned short  us[2];
    signed char     sc[2];
    long            r, d;

    uc[0] = (unsigned char) x;
    uc[1] = (unsigned char) y;
    us[0] = (unsigned short) x;
    us[1] = (unsigned short) y;
    sc[0] = (signed char) x;
    sc[1] = (signed char) y;
    d = uc[0] & ~0x40;
    r = d;
    d = uc[0] | -65;
    r = r * 3 + d;
    d = us[0] & ~0x40;
    r = r * 3 + d;
    d = us[0] ^ -3;
    r = r * 3 + d;
    d = uc[0] | uc[1];
    r = r * 3 + d;
    d = us[0] ^ us[1];
    r = r * 3 + d;
    d = sc[0] & sc[1];
    r = r * 3 + d;
    d = sc[0] | uc[1];
    r = r * 3 + d;
    d = uc[0] & 0xBF;
    r = r * 3 + d;
    d = sc[0] & 0xF0;
    r = r * 3 + d;
    d = (uc[0] & uc[1]) | 0x81;
    r = r * 3 + d;
    return r;
}

/* The same for /, %, ?:, the comma and a value assigned on the way. */
long t_narrow_widen(long x, long y)
{
    unsigned char   uc[2], ub;
    unsigned short  us[2], uw;
    short           ss[2];
    long            r, d;

    uc[0] = (unsigned char) x;
    uc[1] = (unsigned char) y;
    us[0] = (unsigned short) x;
    us[1] = (unsigned short) (y | 1);
    ss[0] = (short) x;
    ss[1] = (short) (y | 1);
    d = (ss[0] * 960) / ss[1];
    r = d;
    d = (ss[0] * 300) % ss[1];
    r = r * 3 + d;
    d = ss[0] / ss[1];
    r = r * 3 + d;
    d = us[0] / us[1];
    r = r * 3 + d;
    d = us[0] % us[1];
    r = r * 3 + d;
    d = uc[0] % (uc[1] | 1);
    r = r * 3 + d;
    d = (y & 2) ? ss[0] * 300 : ss[1];
    r = r * 3 + d;
    d = (y & 4) ? uc[0] : -1;
    r = r * 3 + d;
    d = (y & 4) ? uc[0] : uc[1];
    r = r * 3 + d;
    d = (y & 1) ? us[0] : ss[1];
    r = r * 3 + d;
    d = (r++, uc[0] & ~0x40);
    r = r * 3 + d;
    d = ub = (unsigned char) (x + 3);
    r = r * 3 + d;
    d = uw = us[0];
    r = r * 3 + d;
    d = ub++;
    r = r * 3 + d;
    d = uw += 5;
    r = r * 3 + d;
    return r + ub + uw;
}

/* The value of a narrow assignment, compared: (*d++ = *s++) != 0 stored
 * the byte and then tested the long at the destination. */
long t_assign_cmp(long x, long y)
{
    unsigned char   src[8], dst[16], *d, *s, uc;
    signed char     sc;
    short           ss[4];
    unsigned short  us[4];
    long            r, i;

    for (i = 0; i < 16; i++)
        dst[i] = 0x55;
    for (i = 0; i < 7; i++)
        src[i] = (unsigned char) (x >> i);
    src[7] = 0;
    d = dst;
    s = src;
    while ((*d++ = *s++) != 0)
        ;
    r = d - dst;
    ss[1] = us[1] = 0x1234;
    r = r * 3 + ((ss[0] = (short) x) == (short) y);
    r = r * 3 + ((ss[0] = (short) x) > 5);
    r = r * 3 + ((us[0] = (unsigned short) x) > (unsigned short) y);
    r = r * 3 + ((us[0] = (unsigned short) x) == 65535);
    r = r * 3 + ((uc = (unsigned char) x) == 200);
    r = r * 3 + ((dst[3] = (unsigned char) x) < y);
    r = r * 3 + ((sc = (signed char) x) < 0);
    r = r * 3 + ((dst[2] = 300) == 44);
    r = r * 3 + (ss[2] = (short) y) + 1;
    if ((ss[2] = (short) y) == 0)
        r++;
    return r * 3 + uc + sc + ss[1] + us[1];
}

/* A narrow assignment's value used as a word: (uc = x) == 200 compares
 * as a word and read the byte's slot with move.w (odd address, wrong
 * value).  Every call has the byte 200 and the short -32768. */
long t_assign_cmpw(long x, long y)
{
    unsigned char   uc;
    signed char     sc;
    short           ss;
    long            r;

    r = ((uc = (unsigned char) ((x & ~0xFFL) | 0xC8)) == 200);
    r = r * 3 + ((sc = (signed char) ((x & ~0xFFL) | 0xC8)) == -56);
    r = r * 3 + ((uc = (unsigned char) x) == 200);
    r = r * 3 + ((ss = (short) ((y & ~0xFFFFL) | 0x8000)) == -32768);
    return r * 3 + uc + sc + (ss == -32768);
}
