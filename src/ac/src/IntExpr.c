
/* PDC Compiler - A Freely Distributable C Compiler for the Amiga
 *                Based upon prior work by Matthew Brandt and Jeff Lydiatt.
 *
 * PDC Compiler release 3.3 Copyright (C) 1989 Paul Petersen and Lionel Hummel.
 * PDC Software Distribution (C) 1989 Lionel Hummel and Paul Petersen.
 *
 * This code is freely redistributable upon the conditions that this 
 * notice remains intact and that modified versions of this file not be 
 * distributed as part of the PDC Software Distribution without the express
 * consent of the copyright holders.
 *
 *------------------------------------------------------------------
 *
 * $Log:	IntExpr.c,v $
 * Revision 3.33  90/04/05  22:35:44  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:24:48  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * IntExpr.c
 * 
 * Builds parse tree for int/addr/float values.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

extern TYP     *exprnc();
extern void     opt0();
extern TYP     *init_exprnc();     /* Init.c: exprnc, or the one read ahead */
extern void    *remlit();

/*
 * 32-bit integer constant-expression value.  opt0 will not fold a
 * product outside +/-32767 (32*1024, STACK_NEEDED*2) so address
 * arithmetic stays (d16,An); data initializers and intexpr still
 * need the long result.
 */
/*
 * Force.c turns 64-bit / unsigned long <-> floating conversions into
 * calls of crt/ac_ieeec.c helpers.  A constant argument folds here, so
 * static initialisers such as double d = 5LL or unsigned long u = 3e9
 * still work.  conv_helper gives the helper's index and its argument.
 */
static int      fconst_value();

static const char *const conv_names[] = {
    "__ac_lltod", "__ac_ulltod", "__ac_ultod",
    "__ac_dtoll", "__ac_dtoull", "__ac_dtoul"
};
#define CV_LLTOD    0
#define CV_ULLTOD   1
#define CV_ULTOD    2
#define CV_DTOLL    3
#define CV_DTOULL   4
#define CV_DTOUL    5
#define TWO31       2147483648.0
#define TWO32       4294967296.0

static int
conv_helper(node, arg)
    struct enode   *node;
    struct enode  **arg;
{
    struct enode   *fn, *info;
    int             i;

    if (node == NULL || node->nodetype != en_fcall)
        return -1;
    fn = node->v.p[0];
    info = node->v.p[1];
    if (fn == NULL || fn->nodetype != en_nacon || info == NULL
        || info->nodetype != en_info || info->v.p[0] == NULL)
        return -1;
    for (i = 0; i < 6; i++)
        if (strcmp(fn->v.sp, conv_names[i]) == 0) {
            *arg = info->v.p[0]->v.p[0];
            return i;
        }
    return -1;
}

/* truncate 0 <= a < 2^32 to an unsigned long, on any host */
static unsigned long
fold_dtoul(a)
    double          a;
{
    if (a < TWO31)
        return (unsigned long) (long) a;
    return (unsigned long) (long) (a - TWO31) + 0x80000000UL;
}

/*
 * A folded floating constant converted to a (64-bit) integer: *hi and
 * the returned low half.  Saturates out of range, as the helpers do.
 */
static long
fold_dtoll(a, hi, uns)
    double          a;
    long           *hi;
    int             uns;
{
    unsigned long   h, l;
    int             neg;

    if (a != a) {
        *hi = 0;
        return 0;
    }
    neg = a < 0.0;
    if (neg)
        a = -a;
    if (uns && neg) {
        *hi = 0;
        return 0;
    }
    if (a >= (uns ? TWO32 * TWO32 : TWO32 * TWO31)) {
        if (uns) {
            *hi = -1L;
            return -1L;
        }
        *hi = neg ? (long) 0x80000000UL : 0x7FFFFFFFL;
        return neg ? 0L : -1L;
    }
    h = fold_dtoul(a / TWO32);          /* a / 2^32 is exact */
    l = fold_dtoul(a - ((double) (long) (h >> 1) * 2.0
                        + (double) (long) (h & 1)) * TWO32);
    if (neg) {
        h = U32(~h);
        l = U32(~l + 1);
        if (l == 0)
            h = U32(h + 1);
    }
    *hi = (long) h;
    return (long) l;
}

/*
 * A constant floating expression under an integer conversion (en_cdl,
 * en_cfl or a dto* helper call): 1 with the value, else 0.
 */
static int
fold_real_int(node, hi, lo)
    struct enode   *node;
    long           *hi, *lo;
{
    struct enode   *arg;
    double          a;
    int             k;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_cdl || node->nodetype == en_cfl) {
        if (!fconst_value(node->v.p[0], &a))
            return 0;
        if (a != a || a >= TWO31 || a <= -TWO31 - 1.0)
            *lo = a < 0.0 ? (long) 0x80000000UL : 0x7FFFFFFFL;
        else
            *lo = (long) a;
        *hi = *lo < 0 ? -1L : 0L;
        return 1;
    }
    k = conv_helper(node, &arg);
    if (k < CV_DTOLL || !fconst_value(arg, &a))
        return 0;
    if (k == CV_DTOUL) {
        *lo = (long) (a != a || a <= -1.0 ? 0UL
                      : a >= TWO32 ? 0xFFFFFFFFUL : fold_dtoul(a < 0 ? 0 : a));
        *hi = 0;
        return 1;
    }
    *lo = fold_dtoll(a, hi, k == CV_DTOULL);
    return 1;
}

int             ll_const_value();

int
icon_const_value(node, out)
    struct enode   *node;
    long           *out;
{
    long            a;
    long            b;

    if (node == NULL || out == NULL)
        return 0;
    a = 0;
    b = 0;
    switch (node->nodetype) {
    case en_icon:
        *out = node->v.i;
        return 1;
    case en_uminus:
        if (!icon_const_value(node->v.p[0], &a))
            return 0;
        *out = -a;
        return 1;
    case en_compl:
        if (!icon_const_value(node->v.p[0], &a))
            return 0;
        *out = ~a;
        return 1;
    case en_not:
        if (!icon_const_value(node->v.p[0], &a))
            return 0;
        *out = !a;
        return 1;
    case en_cbl:
    case en_cwl:
        if (!icon_const_value(node->v.p[0], &a))
            return 0;
        /* the value cut to a byte or word, then widened */
        b = node->nodetype == en_cbl ? 0x80L : 0x8000L;
        a &= 2 * b - 1;
        if (node->signedflag && (a & b))
            a -= 2 * b;
        *out = a;
        return 1;
    case en_llcl:
    case en_llcul:
        return ll_const_value(node->v.p[0], &a, out);
    case en_cdl:
    case en_cfl:
    case en_fcall:
        if (node->nodetype != en_fcall
            && icon_const_value(node->v.p[0], out))
            return 1;
        return fold_real_int(node, &a, out);
    case en_cld:
    case en_clf:
        return icon_const_value(node->v.p[0], out);
    case en_add:
    case en_uadd:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a + b;
        return 1;
    case en_sub:
    case en_usub:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a - b;
        return 1;
    case en_mul:
    case en_umul:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a * b;
        return 1;
    case en_div:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b) || b == 0)
            return 0;
        *out = a / b;
        return 1;
    case en_udiv:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b) || b == 0)
            return 0;
        *out = (long) ((unsigned long) a / (unsigned long) b);
        return 1;
    case en_mod:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b) || b == 0)
            return 0;
        *out = a % b;
        return 1;
    case en_umod:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b) || b == 0)
            return 0;
        *out = (long) ((unsigned long) a % (unsigned long) b);
        return 1;
    case en_lsh:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a << (int) b;
        return 1;
    case en_rsh:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        if (node->signedflag == 0)
            *out = (long) ((unsigned long) a >> (int) b);
        else
            *out = a >> (int) b;
        return 1;
    case en_and:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a & b;
        return 1;
    case en_or:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a | b;
        return 1;
    case en_xor:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = a ^ b;
        return 1;
    case en_eq:
    case en_ne:
    case en_lt:
    case en_le:
    case en_gt:
    case en_ge:
    case en_ult:
    case en_ule:
    case en_ugt:
    case en_uge:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b)) {
            double          x, y;

            /* 1.0 == 1.0 */
            if (!fconst_value(node->v.p[0], &x)
                || !fconst_value(node->v.p[1], &y))
                return 0;
            switch (node->nodetype) {
            case en_eq: *out = x == y; break;
            case en_ne: *out = x != y; break;
            case en_lt: *out = x < y; break;
            case en_le: *out = x <= y; break;
            case en_gt: *out = x > y; break;
            case en_ge: *out = x >= y; break;
            default:    return 0;
            }
            return 1;
        }
        switch (node->nodetype) {
        case en_eq:  *out = a == b; break;
        case en_ne:  *out = a != b; break;
        case en_lt:  *out = a < b; break;
        case en_le:  *out = a <= b; break;
        case en_gt:  *out = a > b; break;
        case en_ge:  *out = a >= b; break;
        case en_ult: *out = U32(a) < U32(b); break;
        case en_ule: *out = U32(a) <= U32(b); break;
        case en_ugt: *out = U32(a) > U32(b); break;
        default:     *out = U32(a) >= U32(b); break;
        }
        return 1;
    case en_land:
    case en_lor:
        if (!icon_const_value(node->v.p[0], &a)
            || !icon_const_value(node->v.p[1], &b))
            return 0;
        *out = node->nodetype == en_land ? (a && b) : (a || b);
        return 1;
    case en_cond:
        /* c ? x : y is en_cond(c, en_void(x, y)) */
        if (node->v.p[1] == NULL || !icon_const_value(node->v.p[0], &a))
            return 0;
        return icon_const_value(node->v.p[1]->v.p[a ? 0 : 1], out);
    default:
        return 0;
    }
}

/*
 * A constant 64-bit integer expression as 32-bit halves (*hi, *lo),
 * for long long initialisers (1ULL << 40, 3LL * 1000000000).  Uses only
 * 32-bit arithmetic: the compiler is C89 and self-hosts without long
 * long.  Division is not folded.  Returns 1 if constant.
 */
static void
ll_mul(ah, al, bh, bl, hi, lo)
    unsigned long   ah, al, bh, bl, *hi, *lo;
{
    unsigned long   a0, a1, b0, b1, p0, p1, p2, p3, c;

    a0 = al & 0xffffUL;
    a1 = (al >> 16) & 0xffffUL;
    b0 = bl & 0xffffUL;
    b1 = (bl >> 16) & 0xffffUL;
    p0 = a0 * b0;
    p1 = a0 * b1;
    p2 = a1 * b0;
    p3 = a1 * b1;
    c = (p0 >> 16) + (p1 & 0xffffUL) + (p2 & 0xffffUL);
    *lo = U32((p0 & 0xffffUL) | ((c & 0xffffUL) << 16));
    *hi = U32((c >> 16) + (p1 >> 16) + (p2 >> 16) + p3
              + U32(ah * bl) + U32(al * bh));
}

/*
 * 64-bit constant division in 32-bit halves: a / b, or a % b when mod;
 * sgn for signed operands (quotient towards zero, remainder with the
 * sign of a).  0 if b is 0.
 */
static int
ll_divmod(ah, al, bh, bl, sgn, mod, hi, lo)
    unsigned long   ah, al, bh, bl;
    int             sgn, mod;
    unsigned long  *hi, *lo;
{
    unsigned long   qh, ql, rh, rl, c;
    int             i, na, nb;

    if (bh == 0 && bl == 0)
        return 0;
    na = sgn && (ah & 0x80000000UL) != 0;
    nb = sgn && (bh & 0x80000000UL) != 0;
    if (na) {
        al = U32(~al + 1);
        ah = U32(~ah + (al == 0));
    }
    if (nb) {
        bl = U32(~bl + 1);
        bh = U32(~bh + (bl == 0));
    }
    qh = ql = rh = rl = 0;
    for (i = 0; i < 64; i++) {
        /* r = r << 1 | top bit of a; c: the bit shifted out of r */
        c = (rh >> 31) & 1;
        rh = U32((rh << 1) | ((rl >> 31) & 1));
        rl = U32((rl << 1) | ((ah >> 31) & 1));
        ah = U32((ah << 1) | ((al >> 31) & 1));
        al = U32(al << 1);
        qh = U32((qh << 1) | ((ql >> 31) & 1));
        ql = U32(ql << 1);
        if (c || rh > bh || (rh == bh && rl >= bl)) {
            rh = U32(rh - bh - (rl < bl));
            rl = U32(rl - bl);
            ql |= 1;
        }
    }
    if (mod) {
        qh = rh;
        ql = rl;
    }
    if (mod ? na : na != nb) {
        ql = U32(~ql + 1);
        qh = U32(~qh + (ql == 0));
    }
    *hi = qh;
    *lo = ql;
    return 1;
}

int
ll_const_value(node, hi, lo)
    struct enode   *node;
    long           *hi, *lo;
{
    unsigned long   ah, al, bh, bl, rh, rl;
    long            h, l, v;
    int             n;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        if (node->size == 8 && node->v.p[1] != NULL
            && node->v.p[1]->nodetype == en_icon)
            *hi = node->v.p[1]->v.i;
        else
            *hi = (node->signedflag && node->v.i < 0) ? -1L : 0L;
        *lo = node->v.i;
        return 1;
    case en_clll:
    case en_cull:
        if (!icon_const_value(node->v.p[0], &v))
            return 0;
        *lo = v;
        *hi = (node->nodetype == en_clll && v < 0) ? -1L : 0L;
        return 1;
    case en_cdl:
    case en_cfl:
    case en_fcall:
        return fold_real_int(node, hi, lo);
    case en_cbl:
    case en_cwl:
    case en_llcl:
    case en_llcul:
        if (!icon_const_value(node, &v))
            return 0;
        *lo = v;
        *hi = v < 0 ? -1L : 0L;
        return 1;
    case en_uminus:
    case en_compl:
        if (!ll_const_value(node->v.p[0], &h, &l))
            return 0;
        rh = U32(~h);
        rl = U32(~l);
        if (node->nodetype == en_uminus) {
            rl = U32(rl + 1);
            if (rl == 0)
                rh = U32(rh + 1);
        }
        *hi = (long) rh;
        *lo = (long) rl;
        return 1;
    case en_lladd: case en_ulladd: case en_llsub: case en_ullsub:
    case en_llmul: case en_ullmul: case en_and: case en_or: case en_xor:
    case en_lldiv: case en_ulldiv: case en_llmod: case en_ullmod:
        if (!ll_const_value(node->v.p[0], &h, &l))
            return 0;
        ah = U32(h);
        al = U32(l);
        if (!ll_const_value(node->v.p[1], &h, &l))
            return 0;
        bh = U32(h);
        bl = U32(l);
        switch (node->nodetype) {
        case en_lladd: case en_ulladd:
            rl = U32(al + bl);
            rh = U32(ah + bh + (rl < al));
            break;
        case en_llsub: case en_ullsub:
            rl = U32(al - bl);
            rh = U32(ah - bh - (al < bl));
            break;
        case en_llmul: case en_ullmul:
            ll_mul(ah, al, bh, bl, &rh, &rl);
            break;
        case en_lldiv: case en_ulldiv: case en_llmod: case en_ullmod:
            if (!ll_divmod(ah, al, bh, bl, node->nodetype == en_lldiv
                           || node->nodetype == en_llmod,
                           node->nodetype == en_llmod
                           || node->nodetype == en_ullmod, &rh, &rl))
                return 0;
            break;
        case en_and:
            rh = ah & bh; rl = al & bl;
            break;
        case en_or:
            rh = ah | bh; rl = al | bl;
            break;
        default:
            rh = ah ^ bh; rl = al ^ bl;
            break;
        }
        *hi = (long) rh;
        *lo = (long) rl;
        return 1;
    case en_lsh:
    case en_rsh:
        if (!ll_const_value(node->v.p[0], &h, &l)
            || !icon_const_value(node->v.p[1], &v) || v < 0 || v > 63)
            return 0;
        ah = U32(h);
        al = U32(l);
        n = (int) v;
        if (node->nodetype == en_lsh) {
            if (n >= 32) {
                rh = U32(al << (n - 32));
                rl = 0;
            } else if (n > 0) {
                rh = U32((ah << n) | (al >> (32 - n)));
                rl = U32(al << n);
            } else {
                rh = ah; rl = al;
            }
        } else {
            unsigned long   fill;

            fill = (node->signedflag && (ah & 0x80000000UL)) ? 0xffffffffUL : 0;
            if (n >= 32) {
                rl = n == 32 ? ah : U32((ah >> (n - 32)) | (fill << (64 - n)));
                rh = fill;
            } else if (n > 0) {
                rl = U32((al >> n) | (ah << (32 - n)));
                rh = U32((ah >> n) | (fill << (32 - n)));
            } else {
                rh = ah; rl = al;
            }
        }
        *hi = (long) rh;
        *lo = (long) rl;
        return 1;
    default:
        return 0;
    }
}

/*
 * A constant floating expression, or one under an integer conversion,
 * as a 64-bit integer (hi, lo): for integer initialisers such as
 * unsigned long u = 3e9 or long long n = -1e15.  The low half is right
 * for any 32-bit destination, signed or unsigned, in range.
 */
int
fold_real_const(node, hi, lo)
    struct enode   *node;
    long           *hi, *lo;
{
    double          a;

    if (fold_real_int(node, hi, lo))
        return 1;
    if (!fconst_value(node, &a))
        return 0;
    *lo = fold_dtoll(a, hi, a >= TWO32 * TWO31);
    return 1;
}

long
intexpr()
{
    TYP            *tp;
    struct enode   *node;
    long            val;

    tp = init_exprnc(&node);

    if (tp != NULL) {
        /*
         * Always fold icon trees.  opt4() is skipped when Optimize is off
         * (-n), but #if must still evaluate (NDK types.h uses
         * __STDC_VERSION__ >= 199901).  Pure constant exprs have no
         * address-fold risk that motivated gating opt4.
         */
        opt0(&node);
        if (node != NULL && node->nodetype == en_icon)
            return (node->v.i);
        /* 32*1024 and similar: opt0 keeps the mul (result > 32767). */
        if (icon_const_value(node, &val))
            return val;
        {
            long            hi;

            if (fold_real_const(node, &hi, &val))
                return val;
        }
    }
    error(ERR_SYNTAX,NULL);
    return 0;
}

/* a constant expression's value as a long long: low half returned */
long
intexpr_ll(hi)
    long           *hi;
{
    TYP            *tp;
    struct enode   *node;
    long            val;
    extern long     llcon_hi();

    *hi = 0;
    tp = init_exprnc(&node);
    if (tp != NULL) {
        opt0(&node);
        if (node != NULL && node->nodetype == en_icon) {
            *hi = llcon_hi(node);
            if (node->size != 8 && tp->type != bt_unsigned
                && tp->type != bt_ulonglong)
                *hi = node->v.i < 0 ? -1L : 0L;
            else if (node->size != 8)
                *hi = 0;
            return node->v.i;
        }
        if ((tp->type == bt_longlong || tp->type == bt_ulonglong)
            && ll_const_value(node, hi, &val))
            return val;
        if (icon_const_value(node, &val)) {
            *hi = val < 0 && tp->type != bt_unsigned ? -1L : 0L;
            return val;
        }
        if (fold_real_const(node, hi, &val))
            return val;
    }
    error(ERR_SYNTAX, NULL);
    return 0;
}

struct enode   *
addrexpr()
{
    TYP            *tp;
    struct enode   *node;

    tp = init_exprnc(&node);

    if (tp != NULL) {
        opt4(&node);
        if (node != NULL) {
            switch (node->nodetype) {
            case en_l_ref:
            case en_ul_ref:
            case en_w_ref:
            case en_uw_ref:
            case en_b_ref:
            case en_ub_ref:
                node = node->v.p[0];
            }

            switch (node->nodetype) {
            case en_icon:
            case en_nacon:
            case en_labcon:
            case en_add:
            case en_sub:
                return (node);
            }
        }
    }
    error(ERR_SYNTAX,NULL);
    return NULL;
}

/*
 * double -> float rounding of a folded constant.  Out of range it is
 * an infinity (IEEE), made by overflowing a double, as the C cast is
 * undefined there and the compiler may itself run on any host.
 */
static double
to_single(a)
    double          a;
{
    double          big;

    big = 1e300;
    if (a >= 3.4028235677973366e+38)
        return big * big;
    if (a <= -3.4028235677973366e+38)
        return -big * big;
    return (double) (float) a;
}

static int
fconst_value(node, val)
    struct enode   *node;
    double         *val;

/*
 * Value of a constant floating expression for a static initialiser.
 * opt4 folds double arithmetic; float arithmetic, negation and the
 * float/double/int conversions of constants are folded here, so
 * float f = -1.5f, (float) 2.5 or -INFINITY initialise.  Returns 1
 * with *val set, or 0 if node is not constant.
 */
{
    double          a, b;
    int             lab;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        *val = (double) node->v.i;
        return 1;
    case en_fcon:
        *val = node->v.f;
        return 1;
    case en_d_ref:
    case en_f_ref:
        /* a pooled literal (OutCode.c floatlits) */
        if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_labcon)
            return 0;
        lab = (int) node->v.p[0]->v.i;
        if (node->nodetype == en_d_ref) {
            double         *dp;

            dp = (double *) remlit(lab);
            if (dp == NULL)
                return 0;
            *val = *dp;
        }
        else {
            float          *fp;

            fp = (float *) remlit(lab);
            if (fp == NULL)
                return 0;
            *val = (double) *fp;
        }
        return 1;
    case en_cdf:
        if (!fconst_value(node->v.p[0], &a))
            return 0;
        *val = to_single(a);
        return 1;
    case en_cfd:
    case en_cld:
    case en_clf:
        if (!fconst_value(node->v.p[0], &a))
            return 0;
        *val = a;
        if (node->nodetype == en_clf)
            *val = to_single(a);
        return 1;
    case en_fcall:
        {
            struct enode   *arg;
            long            hi, lo;
            int             k;
            extern long     llcon_hi();

            k = conv_helper(node, &arg);
            if (k < 0 || k > CV_ULTOD || arg == NULL)
                return 0;
            if (ll_const_value(arg, &hi, &lo)) {
                if (arg->nodetype == en_icon && arg->size != 8)
                    hi = lo < 0 ? -1L : 0L;
            } else if ((arg->nodetype == en_clll || arg->nodetype == en_cull)
                       && icon_const_value(arg->v.p[0], &lo))
                hi = (arg->nodetype == en_clll && lo < 0) ? -1L : 0L;
            else if (icon_const_value(arg, &lo))
                hi = lo < 0 ? -1L : 0L;
            else
                return 0;
            if (k == CV_ULTOD)
                hi = 0;
            /* 32-bit halves, whatever the host's long */
            *val = (k == CV_LLTOD
                    ? (double) (long) (U32(hi) >= 0x80000000UL
                                       ? -(long) (0xFFFFFFFFUL - U32(hi)) - 1
                                       : (long) U32(hi))
                    : (double) (long) (U32(hi) >> 1) * 2.0
                      + (double) (hi & 1)) * TWO32
                + ((double) (long) (U32(lo) >> 1) * 2.0
                   + (double) (lo & 1));   /* exact; one rounding */
            return 1;
        }
    case en_uminus:
    case en_fnegs:
    case en_fnegd:
        if (!fconst_value(node->v.p[0], &a))
            return 0;
        *val = -a;
        return 1;
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
        if (!fconst_value(node->v.p[0], &a) || !fconst_value(node->v.p[1], &b))
            return 0;
        switch (node->nodetype) {
        case en_fadds:
        case en_faddd:
            *val = a + b;
            break;
        case en_fsubs:
        case en_fsubd:
            *val = a - b;
            break;
        case en_fmuls:
        case en_fmuld:
            *val = a * b;
            break;
        default:
            *val = a / b;
            break;
        }
        if (node->nodetype == en_fadds || node->nodetype == en_fsubs
            || node->nodetype == en_fmuls || node->nodetype == en_fdivs)
            *val = to_single(*val);
        return 1;
    default:
        return 0;
    }
}

/* fconst_value for a node of real type only (not an integer constant) */
int
real_const_value(node, val)
    struct enode   *node;
    double         *val;
{
    return node != NULL && node->nodetype != en_icon
        && fconst_value(node, val);
}

/*
 * A constant complex expression: the tree of crt/ac_complex.c helper
 * calls Force.c builds (__ac_zmake, __ac_zadd, ... __ac_ztof) on
 * constant operands, folded to its parts, for static initialisers
 * (double complex z = 1.0 + 2.0 * I).  Returns 1 if constant.
 */
static struct enode *
call_arg(node, i, n)
    struct enode   *node;
    int             i, n;
{
    struct enode   *l;
    int             k;

    /* the en_void list holds the last argument first */
    if (node->v.p[1] == NULL || node->v.p[1]->nodetype != en_info)
        return NULL;
    l = node->v.p[1]->v.p[0];
    for (k = n - 1; k > i && l != NULL; k--)
        l = l->v.p[1];
    if (l == NULL)
        return NULL;
    l = l->v.p[0];
    if (l != NULL && l->nodetype == en_m_ref)
        l = l->v.p[0];
    return l;
}

int
cconst_value(node, re, im)
    struct enode   *node;
    double         *re, *im;
{
    struct enode   *fn;
    char           *nm;
    double          ar, ai, br, bi, q, d;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_m_ref)
        node = node->v.p[0];
    if (node->nodetype != en_fcall || (fn = node->v.p[0]) == NULL
        || fn->nodetype != en_nacon)
        return 0;
    nm = fn->v.sp;
    if (strncmp(nm, "__ac_z", 6) != 0 && strcmp(nm, "__ac_ftoz") != 0)
        return 0;
    if (strcmp(nm, "__ac_zmake") == 0)
        return fconst_value(call_arg(node, 0, 2), re)
            && fconst_value(call_arg(node, 1, 2), im);
    if (strcmp(nm, "__ac_ftoz") == 0 || strcmp(nm, "__ac_ztof") == 0
        || strcmp(nm, "__ac_zneg") == 0) {
        if (!cconst_value(call_arg(node, 0, 1), &ar, &ai))
            return 0;
        if (nm[6] == 'n') {
            ar = -ar;
            ai = -ai;
        }
        else if (nm[5] == 'z') {        /* __ac_ztof: round each part */
            ar = to_single(ar);
            ai = to_single(ai);
        }
        *re = ar;
        *im = ai;
        return 1;
    }
    if (!cconst_value(call_arg(node, 0, 2), &ar, &ai)
        || !cconst_value(call_arg(node, 1, 2), &br, &bi))
        return 0;
    if (strcmp(nm, "__ac_zadd") == 0) {
        *re = ar + br;
        *im = ai + bi;
    } else if (strcmp(nm, "__ac_zsub") == 0) {
        *re = ar - br;
        *im = ai - bi;
    } else if (strcmp(nm, "__ac_zmul") == 0) {
        *re = ar * br - ai * bi;
        *im = ar * bi + ai * br;
    } else if (strcmp(nm, "__ac_zdiv") == 0) {
        if (br == 0.0 && bi == 0.0)
            return 0;
        if ((br < 0 ? -br : br) >= (bi < 0 ? -bi : bi)) {
            q = bi / br;
            d = br + bi * q;
            *re = (ar + ai * q) / d;
            *im = (ai - ar * q) / d;
        } else {
            q = br / bi;
            d = br * q + bi;
            *re = (ar * q + ai) / d;
            *im = (ai * q - ar) / d;
        }
    } else
        return 0;
    return 1;
}

double
floatexpr()
{
    TYP            *tp;
    struct enode   *node;
    double          v;

    tp = init_exprnc(&node);
    if (tp != NULL) {
        /* 64-bit or unsigned integer: the Force.c helper call, folded */
        if (tp->type == bt_longlong || tp->type == bt_ulonglong
            || tp->type == bt_unsigned || tp->type == bt_ulong) {
            extern TYP      stddouble;
            extern TYP     *asforcefit();

            asforcefit(NULL, &stddouble, &node, tp);
        }
        opt4(&node);
        if (fconst_value(node, &v))
            return v;
    }
    error(ERR_SYNTAX, NULL);
    return 0;
}
