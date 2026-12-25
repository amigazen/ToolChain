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

/*
 * Frame slots shared between blocks and statements: sibling blocks reuse
 * the same space, and frame temporaries (struct results of calls) are
 * given back after each statement.  Every test keeps a value of an
 * enclosing block live across inner blocks that reuse space, so a slot
 * handed out twice shows as a wrong result.
 */
struct slot4 {
    long            a, b, c, d;
};

static struct slot4
slot_mk(long x)
{
    struct slot4    s;

    s.a = x;
    s.b = x * 3;
    s.c = x + 7;
    s.d = -x;
    return s;
}

static long
slot_sum(struct slot4 s)
{
    return s.a + s.b * 2 + s.c * 5 + s.d * 11;
}

static long
slot_arr(long *p, int n)
{
    long            r = 0;
    int             i;

    for (i = 0; i < n; i++)
        r = r * 3 + p[i];
    return r;
}

/* sibling blocks, nested blocks, outer values live across them */
long t_slot_blocks(long x, long y)
{
    long            outer = x * 5 + y;
    long            r = 0;

    {
        long            a[4];

        a[0] = x; a[1] = y; a[2] = x + y; a[3] = outer;
        r += slot_arr(a, 4);
    }
    {
        long            b[6];
        long            keep = y * 7;

        b[0] = y; b[1] = x; b[2] = 1; b[3] = 2; b[4] = 3; b[5] = keep;
        {
            long            c[2];

            c[0] = keep;
            c[1] = outer;
            r += slot_arr(c, 2);
        }
        r += slot_arr(b, 6) + keep;
    }
    return r + outer;
}

/* struct results of calls in successive statements and in one expression */
long t_slot_sret(long x, long y)
{
    struct slot4    keep;
    long            r;

    keep = slot_mk(x);
    r = slot_sum(slot_mk(y));
    r += slot_sum(slot_mk(x + 1)) + slot_sum(slot_mk(y - 1));
    r += slot_sum(keep);
    {
        struct slot4    t = slot_mk(y * 2);

        r += slot_sum(t) + slot_sum(slot_mk(t.a + keep.b));
    }
    return r + keep.a + keep.d;
}

/* blocks in switch cases and loops, a compound literal in a block */
long t_slot_switch(long x, long y)
{
    long            r = 0;
    int             i;

    for (i = 0; i < 4; i++) {
        switch ((int) ((x + i) & 3)) {
        case 0: {
            struct slot4    a = slot_mk(y + i);

            r += slot_sum(a);
            break;
        }
        case 1: {
            long            b[3];

            b[0] = i; b[1] = y; b[2] = x;
            r += slot_arr(b, 3);
            break;
        }
        case 2: {
            long           *p = (long[]){ x, y, (long) i };

            r += slot_arr(p, 3);
            break;
        }
        default: {
            struct slot4    d = slot_mk(i);
            struct slot4    e = slot_mk(y);

            r += slot_sum(d) - slot_sum(e);
            break;
        }
        }
    }
    return r;
}

/*
 * A value returned as char or short is converted to that type: the caller
 * uses all of D0.  QuickJS's bswap16() gave back 0x00030003 for 0x0300 and
 * the loop it counted for ran over all of memory.
 */
typedef unsigned short rn_u16;
typedef unsigned char rn_u8;

static rn_u16   rn_g;

static rn_u16 rn_swap(rn_u16 x) { return (x >> 8) | (x << 8); }
static short rn_s16(long x) { return x + 1; }
static rn_u8 rn_u8f(long x) { return x * 3; }
static signed char rn_s8(rn_u8 x) { return x << 1; }
static rn_u16 rn_neg(short x) { return x; }
static rn_u16 rn_asg(long x) { return rn_g = x; }
static rn_u16 rn_cond(long x, long y) { return x > y ? x : y; }
static short rn_fp(double d) { return d; }

rn_u16 rn_xswap(rn_u16 x) { return (x >> 8) | (x << 8); }
short rn_xs16(long x) { return x * 5; }
rn_u8 rn_xu8(long x) { return ~x; }
signed char rn_xs8(long x) { return x - 7; }

/* to _Bool: a fraction is true (it was truncated to 0 first) */
static _Bool rn_bd(double d) { return d; }
static _Bool rn_bf(float f) { return f; }
static _Bool rn_bl(long x) { return x; }
_Bool rn_xbd(double d) { return d; }
_Bool rn_xbf(float f) { return f; }

long t_ret_bool(long x, long y)
{
    double          d;
    float           f;

    d = (double) (short) x / 65536.0;
    f = (float) (short) y / 65536.0f;
    return rn_bd(d) + rn_bf(f) * 2 + rn_bl(x) * 4 + rn_xbd(d) * 8
        + rn_xbf(f) * 16 + rn_bd(0.0) * 32 + rn_bf(0.25f) * 64;
}

long t_ret_narrow(long x, long y)
{
    long            r;

    r = rn_swap((rn_u16) x);
    r = r * 3 + rn_s16(x);
    r = r * 3 + rn_u8f(y);
    r = r * 3 + rn_s8((rn_u8) x);
    r = r * 3 + rn_neg((short) y);
    r = r * 3 + rn_asg(x);
    r = r * 3 + rn_cond(x, y);
    r = r * 3 + rn_fp((double) (short) x);
    return r;
}

long t_ret_narrowx(long x, long y)
{
    long            r;

    r = rn_xswap((rn_u16) x);
    r = r * 3 + rn_xs16(y);
    r = r * 3 + rn_xu8(x);
    r = r * 3 + rn_xs8(y);
    return r;
}
