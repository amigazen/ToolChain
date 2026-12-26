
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
 * $Log:	Optimize.c,v $
 * Revision 3.33  90/04/05  22:42:41  lionel
 * Added cases for unsigned *, /, %, *=, /=, and %= expressions.
 * 
 * Revision 3.32  90/02/03  16:24:59  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Optimize.c
 * 
 * Applies the various optimizations known by PDC.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

extern struct enode *makenode();
extern void    *remlit();
extern void    *getlit();
extern long     floatlit();
extern void     dbl_words();

void            fold_const();

/*
 * The target's long is 32 bits.  A 64-bit host (macOS) must fold and print
 * constants as the Amiga-hosted compiler does: keep the low 32 bits, signed.
 * Identity where long is already 32 bits.
 */
static long
icon_wrap32(v)
    long v;
{
    unsigned long   u;

    u = (unsigned long) v & 0xFFFFFFFFUL;
    if (u & 0x80000000UL)
        return -(long) (~u & 0xFFFFFFFFUL) - 1L;
    return (long) u;
}

static long
icon_mul(a, b)
    long a, b;
{
    /* Full 32-bit product.  u16_product(256, 1024) is 262144, but
     * icon16() used to ICON16L that to 0 and accept the fold, so
     * CORPUS_SIZE (256UL * 1024) became a 0-byte AllocVec.
     */
    return safe_lmul(a, b);
}

/*
 * opt0 icon folding must stay within 16-bit range.  Otherwise ac-self folds
 * 192*2048 into 393216 and emits invalid displacements (393218(A0), -65546(A5)).
 * Test the real value: ICON16L first made 262144 look like 0 and "fit".
 */
static int
icon16(v)
    long v;
{
    return v >= -32768L && v <= 32767L;
}

/*
 * dooper must not fold address arithmetic into en_icon values outside the
 * 680x0 (d16,An) range.  opt0 still calls dooper for en_lsh/en_rsh/en_and
 * (192<<11 -> 393216) and for en_div/en_mod without icons_fold_* guards.
 *
 * Bitwise/shift folds are full 32-bit (BearSSL BR_HASHDESC_* etc.).  Add/sub
 * /mul stay 16-bit here; address emitters must still validate (d16,An).
 */
static int
icon_fold_result(r)
    long r;
{
    /*
     * Any 32-bit value: the address emitters check d16 range themselves
     * (isshort / d16_ok / make_frame_ref), and callers wrap r to 32 bits
     * so a 64-bit-long host folds what the Amiga does.  The 16-bit limit
     * left 64L * 1024 as move.l #1024 / asl.l #6 at run time.
     */
    return r == icon_wrap32(r);
}

/*
 * A long long icon (size 8) keeps its high half apart: its add/sub/mul/
 * negate folds stay within 16 bits as before, where both halves agree.
 */
static int
icon_fold_ok(ep, r)
    struct enode   *ep;
    long            r;
{
    if ((ep->v.p[0] != NULL && ep->v.p[0]->size == 8)
        || (ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon
            && ep->v.p[1]->size == 8)
        || ep->size == 8)
        return r >= -32768L && r <= 32767L;
    return icon_fold_result(r);
}

/* Data/init constant fold: any 32-bit long result is fine. */
static int
icon_fold_data(r)
    long r;
{
    (void)r;
    return 1;
}

void            dooper();

/*
 * opt0 calls dooper on dual-en_icon trees for several opcodes.  Guard here
 * so a folded add/sub/mul result outside (d16,An) range is never stored as
 * en_icon; shifts and bitwise ops may be full 32-bit.
 */
static void
icons_fold_dooper(node)
    struct enode  **node;
{
    struct enode   *ep;
    long            r;
    int             dataok;

    ep = *node;
    if (ep->v.p[0]->nodetype != en_icon || ep->v.p[1]->nodetype != en_icon)
        return;
    if ((ep->v.p[0]->size == 8 || ep->v.p[1]->size == 8)
        && (ep->nodetype == en_lsh || ep->nodetype == en_rsh
            || ep->nodetype == en_and || ep->nodetype == en_or
            || ep->nodetype == en_xor)) {
        /*
         * 64-bit operands (1ULL << 3, MBEDTLS_SSL_EXT_MASK(a) | ...):
         * fold only when the value fits 0..2^31-1, so a 32-bit long host
         * (SAS/C, self-host) computes the same thing, and keep size 8 so
         * is_ll_expr still sees a long long (a size-4 icon arm of ?: went
         * down the double path, .Fl2d, and stored garbage).
         */
        long            a0, a1;
        int             k;

        for (k = 0; k < 2; k++) {
            struct enode   *op;

            /* a size-8 icon keeps its high half in v.p[1] (llcon_hi) */
            op = ep->v.p[k];
            if (op->size == 8 && op->v.p[1] != NULL
                && (op->v.p[1]->nodetype != en_icon || op->v.p[1]->v.i != 0))
                return;
        }
        a0 = ep->v.p[0]->v.i;
        a1 = ep->v.p[1]->v.i;
        if (a0 < 0 || a1 < 0 || a0 > 0x7fffffffL || a1 > 0x7fffffffL)
            return;
        if ((ep->nodetype == en_lsh || ep->nodetype == en_rsh) && a1 > 30)
            return;
        if (ep->nodetype == en_lsh && (a0 >> (30 - (int) a1)) != 0)
            return;
        dooper(node);
        if ((*node)->nodetype == en_icon) {
            (*node)->size = 8;
            (*node)->v.p[1] = NULL;     /* high half 0 */
            (*node)->signedflag = 0;
        }
        return;
    }
    dataok = 0;
    switch (ep->nodetype) {
    case en_add:
        r = icon_wrap32(ep->v.p[0]->v.i + ep->v.p[1]->v.i);
        break;
    case en_sub:
        r = icon_wrap32(ep->v.p[0]->v.i - ep->v.p[1]->v.i);
        break;
    case en_mul:
        r = icon_wrap32(icon_mul(ep->v.p[0]->v.i, ep->v.p[1]->v.i));
        break;
    case en_div:
        r = safe_ldiv(ep->v.p[0]->v.i, ep->v.p[1]->v.i);
        break;
    case en_mod:
        r = safe_lmod(ep->v.p[0]->v.i, ep->v.p[1]->v.i);
        break;
    case en_lsh:
        r = ep->v.p[0]->v.i << ep->v.p[1]->v.i;
        dataok = 1;
        break;
    case en_rsh:
        if (ep->signedflag == 0)    /* 32-bit, not the host's 64-bit long */
            r = icon_wrap32((long) (((unsigned long) ep->v.p[0]->v.i
                & 0xFFFFFFFFUL) >> (int) ep->v.p[1]->v.i));
        else
            r = ep->v.p[0]->v.i >> ep->v.p[1]->v.i;
        dataok = 1;
        break;
    case en_and:
        r = ep->v.p[0]->v.i & ep->v.p[1]->v.i;
        dataok = 1;
        break;
    case en_or:
        r = ep->v.p[0]->v.i | ep->v.p[1]->v.i;
        dataok = 1;
        break;
    case en_xor:
        r = ep->v.p[0]->v.i ^ ep->v.p[1]->v.i;
        dataok = 1;
        break;
    default:
        dooper(node);
        return;
    }
    if (dataok) {
        if (!icon_fold_data(r))
            return;
    } else if (!icon_fold_ok(ep, r))
        return;
    dooper(node);
}

static int
icons_fold_add(a, b)
    long a, b;
{
    (void) a;
    (void) b;
    return 1;           /* dooper wraps the result to 32 bits */
}

static int
icons_fold_sub(a, b)
    long a, b;
{
    (void) a;
    (void) b;
    return 1;           /* dooper wraps the result to 32 bits */
}

static int
icons_fold_mul(a, b)
    long a, b;
{
    long r;

    (void) a;
    (void) b;
    (void) r;
    return 1;           /* dooper wraps the result to 32 bits */
}

int
fetchdouble(node, result)
    struct enode   *node;
    double         *result;
{
    double         *ptr;
    int            *rp;

    if (result == NULL)
        return (0);

    /* No "0.0" literal - two long stores (IEEE +0.0). */
    rp = (int *) (void *) result;
    rp[0] = 0;
    rp[1] = 0;

    if (node->nodetype == en_d_ref) {
        if (node->v.p[0]->nodetype == en_labcon) {
            if ((ptr = (double *) getlit(node->v.p[0]->v.i)) != NULL) {
                rp = (int *) (void *) result;
                rp[0] = ((int *) (void *) ptr)[0];
                rp[1] = ((int *) (void *) ptr)[1];
                return (1);
            }
        }
    }
    return (0);
}

/*
 * IEEE bit tests for 0 / 1 identities in opt0 - avoids emitting soft-float
 * compares for `d == 0.0` / `d == 1.0` when folding trees.
 */
/* 1 for +0.0, -1 for -0.0, else 0 */
static int
dbl_zero(d)
    double         *d;
{
    unsigned int    u[2];

    dbl_words(d, u);
    if ((u[0] & 0x7fffffffUL) != 0UL || u[1] != 0UL)
        return 0;
    return (u[0] & 0x80000000UL) ? -1 : 1;
}

static int
dbl_is_one(d)
    double         *d;
{
    unsigned int    u[2];

    dbl_words(d, u);
    return (u[0] == 0x3ff00000UL && u[1] == 0UL);
}

/* A 64-bit (long long) constant: see dooper. */
static int
icon64(ep)
    struct enode   *ep;
{
    return ep != NULL && ep->nodetype == en_icon && ep->size == 8
        && ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon;
}

void
dooper(node)

/*
 * dooper will execute a constant operation in a node and modify the node to
 * be the result of the operation.
 */
    struct enode  **node;
{
    struct enode   *ep;
    double          rval;

    ep = *node;
    /*
     * A 64-bit constant is an en_icon of size 8 with its high word in an
     * en_icon at v.p[1] (Expr.c llconst).  The folds below are 32-bit and
     * would drop the high word (-5LL became a 4-byte -5 argument), so
     * only - and ~ are folded here, in 64 bits; the rest is left alone.
     */
    if (icon64(ep->v.p[0]) || ((ep->nodetype != en_uminus
                                && ep->nodetype != en_not
                                && ep->nodetype != en_compl)
                               && icon64(ep->v.p[1]))) {
        struct enode   *c = ep->v.p[0];
        unsigned long   lo, hi;

        if (ep->nodetype != en_uminus && ep->nodetype != en_compl)
            return;
        lo = (unsigned long) c->v.i & 0xFFFFFFFFUL;
        hi = (unsigned long) c->v.p[1]->v.i & 0xFFFFFFFFUL;
        hi = ~hi & 0xFFFFFFFFUL;
        lo = ~lo & 0xFFFFFFFFUL;
        if (ep->nodetype == en_uminus) {
            lo = (lo + 1) & 0xFFFFFFFFUL;
            if (lo == 0)
                hi = (hi + 1) & 0xFFFFFFFFUL;
        }
        ep->nodetype = en_icon;
        ep->v.i = icon_wrap32((long) lo);
        ep->v.p[1] = makenode(en_icon, icon_wrap32((long) hi), NULL);
        ep->v.p[1]->constflag = 1;
        ep->size = 8;
        ep->constflag = 1;
        ep->signedflag = c->signedflag;
        return;
    }
    switch (ep->nodetype) {
    case en_uminus:
        {
            long r;

            r = icon_wrap32(-ep->v.p[0]->v.i);
            if (!icon_fold_ok(ep, r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_not:
        ep->nodetype = en_icon;
        ep->v.i = !ep->v.p[0]->v.i;
        break;
    case en_compl:
        {
            long r;

            r = ~ep->v.p[0]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_add:
        {
            long r;

            r = icon_wrap32(ep->v.p[0]->v.i + ep->v.p[1]->v.i);
            if (!icon_fold_ok(ep, r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_sub:
        {
            long r;

            r = icon_wrap32(ep->v.p[0]->v.i - ep->v.p[1]->v.i);
            if (!icon_fold_ok(ep, r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_mul:
        {
            long r;

            r = icon_wrap32(icon_mul(ep->v.p[0]->v.i, ep->v.p[1]->v.i));
            if (!icon_fold_ok(ep, r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_div:
        {
            long r;

            r = safe_ldiv(ep->v.p[0]->v.i, ep->v.p[1]->v.i);
            if (!icon_fold_result(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_lsh:
        {
            long r;

            r = ep->v.p[0]->v.i << ep->v.p[1]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_rsh:
        {
            long r;

            if (ep->signedflag == 0)
                r = icon_wrap32((long) (((unsigned long) ep->v.p[0]->v.i
                    & 0xFFFFFFFFUL) >> (int) ep->v.p[1]->v.i));
            else
                r = ep->v.p[0]->v.i >> ep->v.p[1]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_and:
        {
            long r;

            r = ep->v.p[0]->v.i & ep->v.p[1]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_or:
        {
            long r;

            r = ep->v.p[0]->v.i | ep->v.p[1]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_xor:
        {
            long r;

            r = ep->v.p[0]->v.i ^ ep->v.p[1]->v.i;
            if (!icon_fold_data(r))
                break;
            ep->nodetype = en_icon;
            ep->v.i = r;
        }
        break;
    case en_land:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i && ep->v.p[1]->v.i;
        break;
    case en_lor:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i || ep->v.p[1]->v.i;
        break;
    case en_lt:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i < ep->v.p[1]->v.i;
        break;
    case en_le:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i <= ep->v.p[1]->v.i;
        break;
    case en_gt:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i > ep->v.p[1]->v.i;
        break;
    case en_ge:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i >= ep->v.p[1]->v.i;
        break;
    /* unsigned compares: 32-bit unsigned values (long is 64-bit on hosts) */
    case en_ult:
        ep->nodetype = en_icon;
        ep->v.i = U32(ep->v.p[0]->v.i) < U32(ep->v.p[1]->v.i);
        break;
    case en_ule:
        ep->nodetype = en_icon;
        ep->v.i = U32(ep->v.p[0]->v.i) <= U32(ep->v.p[1]->v.i);
        break;
    case en_ugt:
        ep->nodetype = en_icon;
        ep->v.i = U32(ep->v.p[0]->v.i) > U32(ep->v.p[1]->v.i);
        break;
    case en_uge:
        ep->nodetype = en_icon;
        ep->v.i = U32(ep->v.p[0]->v.i) >= U32(ep->v.p[1]->v.i);
        break;
    case en_eq:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i == ep->v.p[1]->v.i;
        break;
    case en_ne:
        ep->nodetype = en_icon;
        ep->v.i = ep->v.p[0]->v.i != ep->v.p[1]->v.i;
        break;
    case en_cdl:
    case en_cfl:
        ep->nodetype = en_icon;
        ep->v.i = (long) ep->v.p[0]->v.f;
        break;
    case en_cld:
        rval = (double) ep->v.p[0]->v.i;
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    case en_fnegd:
        rval = -(ep->v.p[0]->v.f);
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    case en_faddd:
        rval = ep->v.p[0]->v.f + ep->v.p[1]->v.f;
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    case en_fsubd:
        rval = ep->v.p[0]->v.f - ep->v.p[1]->v.f;
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    case en_fmuld:
        rval = ep->v.p[0]->v.f * ep->v.p[1]->v.f;
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    case en_fdivd:
        rval = ep->v.p[0]->v.f / ep->v.p[1]->v.f;
        ep = makenode(en_labcon, floatlit(rval), NULL);
        *node = makenode(en_d_ref, ep, NULL);
        break;
    }
    if ((*node)->nodetype == en_icon)
        (*node)->v.i = icon_wrap32((*node)->v.i);
}

int
pwrof2(i)

/*
 * return which power of two i is or -1.
 */
    int             i;
{
    int             p, q;

    q = 2;
    p = 1;
    while (q > 0) {
        if (q == i)
            return p;
        q <<= 1;
        ++p;
    }
    return -1;
}

int
mod_mask(i)

/*
 * make a mod mask for a power of two.
 */
    int             i;
{
    int             m;

    m = 0;
    while (i--)
        m = (m << 1) | 1;
    return m;
}

void
ref_double(node)
    struct enode   *node;
{
    struct enode   *ep;
    double         *dptr;

    ep = node->v.p[0];
    if (ep->nodetype != en_fcon) {
        if (ep->nodetype != en_d_ref)
            return;
        if (ep->v.p[0]->nodetype != en_labcon)
            return;
        if (getlit(ep->v.p[0]->v.i) == NULL) 
            return;
    }

    ep = node->v.p[0];
    if (ep->nodetype != en_fcon) {
        dptr = (double *) remlit(ep->v.p[0]->v.i);
        /* Copy IEEE bits - no soft-float load/store. */
        ((int *) (void *) &ep->v.f)[0] = ((int *) (void *) dptr)[0];
        ((int *) (void *) &ep->v.f)[1] = ((int *) (void *) dptr)[1];
        ep->nodetype = en_fcon;
    }
}


void
ref2_double(node)
    struct enode   *node;
{
    int             i;
    struct enode   *ep;
    double         *dptr;

    for (i = 0; i < 2; i++) {
        ep = node->v.p[i];
        if (ep->nodetype != en_fcon) {
            if (ep->nodetype != en_d_ref)
                return;
            if (ep->v.p[0]->nodetype != en_labcon)
                return;
            if (getlit(ep->v.p[0]->v.i) == NULL) 
                return;
        }
    }

    for (i = 0; i < 2; i++) {
        ep = node->v.p[i];
        if (ep->nodetype != en_fcon) {
            if ((dptr = (double *) remlit(ep->v.p[0]->v.i)) != NULL) {
                ((int *) (void *) &ep->v.f)[0] =
                    ((int *) (void *) dptr)[0];
                ((int *) (void *) &ep->v.f)[1] =
                    ((int *) (void *) dptr)[1];
                ep->nodetype = en_fcon;
            }
        }
    }
}

/* a genuine 16-bit constant: not a SAS/C sizeof-poisoned value */
static int
plain_icon16(ep, pv)
    struct enode   *ep;
    long           *pv;
{
    if (ep == NULL || ep->nodetype != en_icon || ep->size == 8)
        return 0;
    if (!icon16(ep->v.i) || ICON16L(ep->v.i) != ep->v.i)
        return 0;
    *pv = ep->v.i;
    return 1;
}

/*
 * (X + c1) + c2 and (X + c1) - c2 -> X + (c1 +/- c2), for X + c1 an en_add
 * and every constant a plain 16-bit value.  p->a.b through a pointer was
 * (p + 8) + 4: move.l A3,D0 / addq.l #8,D0 / move.l D0,A0 / 4(A0) where
 * 12(A3) does.  Only 16-bit sums, so (d16,An) displacements stay legal.
 */
static void
add_reassoc(node)
    struct enode  **node;
{
    struct enode   *ep, *in;
    long            c1, c2, r;

    ep = *node;
    if (!plain_icon16(ep->v.p[1], &c2))
        return;
    in = ep->v.p[0];
    if (in == NULL || in->nodetype != en_add)
        return;
    if (!plain_icon16(in->v.p[1], &c1))
        return;
    r = ep->nodetype == en_sub ? c1 - c2 : c1 + c2;
    if (!icon16(r))
        return;
    ep->nodetype = en_add;
    ep->v.p[0] = in->v.p[0];
    ep->v.p[1] = makenode(en_icon, r, NULL);
    if (r == 0)
        *node = ep->v.p[0];
}

/*
 * a + (x + c) and (x + c) + a -> (a + x) + c: the constant goes outermost,
 * where the address code makes it a displacement (dst + (base + 16) was
 * moveq #16,D1 / add.l D1,D0 / add.l _dst,D0 / move.l D0,A0; now
 * 16(A0,Dn) or lea).  32-bit add is associative mod 2^32.
 */
extern int      natural_size();

static int
size32(ep)
    struct enode   *ep;
{
    return ep->size == 4 || ep->size == 0;
}

/* a 32-bit value, never one a narrow evaluation could wrap */
static int
nat32(ep)
    struct enode   *ep;
{
    return ep != NULL && size32(ep) && natural_size(ep) == 4;
}

static void
add_const_out(node)
    struct enode  **node;
{
    struct enode   *ep, *in, *other;
    long            c;

    ep = *node;
    /*
     * Both adds 32-bit (size 4, or 0 before sizes are set) over 32-bit
     * operands: a narrow add wraps at its own width.
     */
    if (ep->nodetype != en_add || !size32(ep))
        return;
    in = ep->v.p[1];
    other = ep->v.p[0];
    if (in == NULL || in->nodetype != en_add || !size32(in)
        || !nat32(in->v.p[0]) || !plain_icon16(in->v.p[1], &c)) {
        in = ep->v.p[0];
        other = ep->v.p[1];
        if (in == NULL || in->nodetype != en_add || !size32(in)
            || !nat32(in->v.p[0]) || !plain_icon16(in->v.p[1], &c))
            return;
    }
    if (other == NULL || other->nodetype == en_icon || !nat32(other))
        return;
    ep->v.p[0] = makenode(en_add, other, in->v.p[0]);
    ep->v.p[0]->size = ep->size;
    ep->v.p[0]->signedflag = ep->signedflag;
    ep->v.p[1] = in->v.p[1];
}

void
opt0(node)

/*
 * opt0 - delete useless expressions and combine constants.
 * 
 * opt0 will delete expressions such as x + 0, x - 0, x * 0, x * 1, 0 / x, x /
 * 1, x mod 0, etc from the tree pointed to by node and combine obvious
 * constant operations. It cannot combine name and label constants but will
 * combine icon type nodes.
 */
    struct enode  **node;
{
    struct enode   *ep;
    int             sc;
    long            val;
    double          dval;

    ep = *node;

    if (ep == NULL)
        return;

    switch ((*node)->nodetype) {
    case en_b_ref:
    case en_ub_ref:
    case en_w_ref:      /* optimize unary node */
    case en_uw_ref:
    case en_l_ref:
    case en_ul_ref:
    case en_ll_ref:
    case en_ull_ref:
    case en_m_ref:
    case en_d_ref:
    case en_f_ref:
    case en_cbw:
    case en_cbl:
    case en_cwl:
    case en_cfd:
    case en_cdf:
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
    case en_llcl:
    case en_llcul:

    case en_info:
        opt0(&((*node)->v.p[0]));
        return;
        break;

    case en_ainc:
    case en_adec:
    case en_faincs:
    case en_fadecs:
    case en_faincd:
    case en_fadecd:
        opt0(&((*node)->v.p[0]));
        opt0(&((*node)->v.p[1]));
        return;

    case en_not:
    case en_compl:
    case en_uminus:
        opt0(&(ep->v.p[0]));
        if (ep->v.p[0]->nodetype == en_icon)
            dooper(node);
        return;
    case en_add:
    case en_sub:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[0]->nodetype == en_icon) {
            if (ep->v.p[1]->nodetype == en_icon) {
                if (ep->nodetype == en_sub) {
                    if (icons_fold_sub(ep->v.p[0]->v.i, ep->v.p[1]->v.i))
                        dooper(node);
                }
                else if (icons_fold_add(ep->v.p[0]->v.i, ep->v.p[1]->v.i))
                    dooper(node);
                return;
            }
            /*
             * Compare the full icon, not ICON16L.  Poisoned values of the
             * form (e_sc<<16)|n have a zero low half; treating those as
             * "add 0" dropped struct field offsets and emitted (A0) instead
             * of n(A0).  Gen-2 then corrupted SYM.next and ran away writing
             * gigabytes of console output.
             */
            if (ep->v.p[0]->v.i == 0) {
                if (ep->nodetype == en_sub) {
                    ep->v.p[0] = ep->v.p[1];
                    ep->nodetype = en_uminus;
                }
                else
                    *node = ep->v.p[1];
                return;
            }
        }
        else if (ep->v.p[1]->nodetype == en_icon) {
            if (ep->v.p[1]->v.i == 0) {
                *node = ep->v.p[0];
                return;
            }
            add_reassoc(node);
        }
        else
            add_const_out(node);
        return;
    case en_mul:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[0]->nodetype == en_icon) {
            if (ep->v.p[1]->nodetype == en_icon) {
                if (icons_fold_mul(ep->v.p[0]->v.i, ep->v.p[1]->v.i))
                    dooper(node);
                return;
            }
            val = ep->v.p[0]->v.i;
            if (val == 0) {
                *node = ep->v.p[0];
                return;
            }
            if (val == 1) {
                *node = ep->v.p[1];
                return;
            }
            sc = pwrof2((int) val);
            if (sc != -1) {
                swap_nodes(ep);
                ep->v.p[1]->v.i = sc;
                ep->nodetype = en_lsh;
                opt0(node);     /* the shift rules: (x + c) << k */
                return;
            }
        }
        else if (ep->v.p[1]->nodetype == en_icon) {
            val = ep->v.p[1]->v.i;
            if (val == 0) {
                *node = ep->v.p[1];
                return;
            }
            if (val == 1) {
                *node = ep->v.p[0];
                return;
            }
            sc = pwrof2((int) val);
            if (sc != -1) {
                ep->v.p[1]->v.i = sc;
                ep->nodetype = en_lsh;
                opt0(node);     /* the shift rules: (x + c) << k */
                return;
            }
        }
        break;
    case en_div:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[0]->nodetype == en_icon) {
            if (ep->v.p[1]->nodetype == en_icon) {
                icons_fold_dooper(node);
                return;
            }
            if (ep->v.p[0]->v.i == 0) { /* 0/x */
                *node = ep->v.p[0];
                return;
            }
        }
        else if (ep->v.p[1]->nodetype == en_icon) {
            val = ep->v.p[1]->v.i;
            if (val == 1) { /* x/1 */
                *node = ep->v.p[0];
                return;
            }
            /*
             * Signed x / 2^k is not x >> k for negative x (C truncates
             * toward zero): GenCode gen_const_div_ok emits the rounding
             * fix-up.  en_udiv never reaches this case.
             */
        }
        break;
    case en_udiv:
        /*
         * Unsigned divide: SIZE_MAX / 8 (Mbed TLS) was left as move.l #-1
         * then lsr.l #3 at run time.  Fold with 32-bit unsigned arithmetic;
         * a quotient is not an address, so the full 32 bits are fine (as
         * for shifts and bitwise ops).
         */
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[1]->nodetype == en_icon) {
            unsigned long   a, b;

            b = (unsigned long) ep->v.p[1]->v.i & 0xFFFFFFFFUL;
            if (b == 1) {
                *node = ep->v.p[0];
                return;
            }
            if (b != 0 && ep->v.p[0]->nodetype == en_icon) {
                a = (unsigned long) ep->v.p[0]->v.i & 0xFFFFFFFFUL;
                ep->nodetype = en_icon;
                ep->v.i = icon_wrap32((long) (a / b));
                return;
            }
        }
        break;
    case en_mod:
    case en_umod:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[1]->nodetype == en_icon) {
            if (ep->v.p[0]->nodetype == en_icon) {
                icons_fold_dooper(node);
                return;
            }
            /* Only unsigned x % 2^k is x & (2^k - 1). */
            if (! Options.MulDiv32 && ep->nodetype == en_umod) {
                sc = pwrof2((int) (ep->v.p[1]->v.i));
                if (sc != -1) {
                    ep->v.p[1]->v.i = mod_mask(sc);
                    ep->nodetype = en_and;
                }
            }
        }
        break;
    case en_and:
    case en_or:
    case en_xor:
    case en_rsh:
    case en_lsh:
    case en_lt:
    case en_le:
    case en_gt:
    case en_ge:
    case en_ult:            /* unsigned compares: PSA_HASH_LENGTH(alg) */
    case en_ule:            /* under len > ... stayed a runtime ?: chain */
    case en_ugt:
    case en_uge:
    case en_eq:
    case en_ne:
    case en_land:
    case en_lor:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[0]->nodetype == en_icon &&
            ep->v.p[1]->nodetype == en_icon) {
            icons_fold_dooper(node);
            break;
        }
        /* 0 && x and 1 || x: x is not evaluated, so its calls go too */
        if ((ep->nodetype == en_land || ep->nodetype == en_lor)
            && ep->v.p[0]->nodetype == en_icon && ep->v.p[0]->size != 8
            && (ep->v.p[0]->v.i != 0) == (ep->nodetype == en_lor)) {
            ep->v.i = ep->nodetype == en_lor;
            ep->nodetype = en_icon;
            break;
        }
        /*
         * (x + c) << k -> (x << k) + (c << k), so p[i + 2] indexes with a
         * displacement (8(A0,D0.l)) instead of addq / asl / add.  Shifts
         * left distribute over 32-bit addition mod 2^32.  Only for an
         * 8-bit displacement (GenCode icon_d8): a larger one is better
         * left as (x + c) indexed with a scale.
         */
        if (ep->nodetype == en_lsh && size32(ep)
            && ep->v.p[1]->nodetype == en_icon
            && ep->v.p[1]->v.i >= 0 && ep->v.p[1]->v.i <= 3
            && ep->v.p[0]->nodetype == en_add && size32(ep->v.p[0])) {
            long            c;
            struct enode   *in;

            in = ep->v.p[0];
            if (plain_icon16(in->v.p[1], &c) && nat32(in->v.p[0])
                && in->v.p[0]->nodetype != en_icon
                && (c << (int) ep->v.p[1]->v.i) >= -128L
                && (c << (int) ep->v.p[1]->v.i) <= 119L) {
                struct enode   *sh;

                sh = makenode(en_lsh, in->v.p[0], ep->v.p[1]);
                sh->size = ep->size;
                sh->signedflag = ep->signedflag;
                ep->nodetype = en_add;
                ep->v.p[0] = sh;
                ep->v.p[1] = makenode(en_icon,
                                      c << (int) ep->v.p[1]->v.i, NULL);
                break;
            }
        }
        /*
         * x & 0xFFFFFFFF, x | 0, x ^ 0 are x: the uint32 masks in
         * crypto code (ROTL, carries) were an and.l #-1 each.  Only
         * when the operand already has the node's 32-bit size and
         * signedness.
         */
        if (ep->v.p[1]->nodetype == en_icon && ep->size == 4 &&
            ep->v.p[0]->size == 4 &&
            ep->v.p[0]->signedflag == ep->signedflag) {
            unsigned long   m;

            m = (unsigned long) ep->v.p[1]->v.i & 0xFFFFFFFFUL;
            if ((ep->nodetype == en_and && m == 0xFFFFFFFFUL) ||
                ((ep->nodetype == en_or || ep->nodetype == en_xor) &&
                 m == 0)) {
                *node = ep->v.p[0];
                return;
            }
        }
        break;
    case en_asand:
    case en_asor:
    case en_asadd:
    case en_assub:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        break;
    case en_asmul:
    case en_asumul:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[1]->nodetype == en_icon) {
            val = ep->v.p[1]->v.i;
            if (val == 0) {
                (*node)->nodetype = en_assign;
                return;
            }
            if (val == 1) {
                *node = ep->v.p[0];
                return;
            }
            sc = pwrof2((int) val);
            if (sc != -1) {
                ep->v.p[1]->v.i = sc;
                ep->nodetype = en_aslsh;
            }
        }
        break;
    case en_asdiv:
    case en_asudiv:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[1]->nodetype == en_icon) {
            val = ep->v.p[1]->v.i;
            if (val == 1) {
                *node = ep->v.p[0];
                return;
            }
            /* Only unsigned x /= 2^k is a (logical) x >>= k. */
            if (! Options.MulDiv32 && ep->nodetype == en_asudiv) {
                sc = pwrof2((int) val);
                if (sc != -1) {
                    ep->v.p[1]->v.i = sc;
                    ep->nodetype = en_asrsh;
                    ep->signedflag = 0;
                }
            }
        }
        break;
    case en_asmod:
    case en_asumod:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (ep->v.p[1]->nodetype == en_icon) {
            if (! Options.MulDiv32 && ep->nodetype == en_asumod) {
                val = ep->v.p[1]->v.i;
                sc = pwrof2((int) val);
                if (sc != -1) {
                    ep->v.p[1]->v.i = mod_mask(sc);
                    ep->nodetype = en_asand;
                }
            }
        }
        break;
    case en_cond:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]->v.p[0]));
        opt0(&(ep->v.p[1]->v.p[1]));
        if (ep->v.p[0]->nodetype == en_icon) {
            if (ep->v.p[0]->v.i) 
                *node = ep->v.p[1]->v.p[0];
            else
                *node = ep->v.p[1]->v.p[1];
        }
        break;
    case en_asrsh:
    case en_aslsh:
    case en_fcall:
    case en_void:
    case en_assign:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        break;
    case en_fnegd:
    case en_fnegs:
        opt0(&(ep->v.p[0]));
        ref_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon)
            dooper(node);
        break;
    /*
     * Only the IEEE-exact identities fold: X + -0, -0 + X, X - +0,
     * -0 - X (-> -X), X * 1, 1 * X and X / 1.  0 * X, 0 / X and X + +0
     * do not hold for NaN, infinities or -0.
     */
    case en_faddd:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (fetchdouble(ep->v.p[0], &dval) && dbl_zero(&dval) < 0) {
            *node = ep->v.p[1];         /* -0 + X */
            (void) remlit(ep->v.p[0]->v.p[0]->v.i);
            return;
        }
        if (fetchdouble(ep->v.p[1], &dval) && dbl_zero(&dval) < 0) {
            *node = ep->v.p[0];         /* X + -0 */
            (void) remlit(ep->v.p[1]->v.p[0]->v.i);
            return;
        }
        ref2_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon && ep->v.p[1]->nodetype == en_fcon)
            dooper(node);
        break;
    case en_fsubd:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (fetchdouble(ep->v.p[0], &dval) && dbl_zero(&dval) < 0) {
            (void) remlit(ep->v.p[0]->v.p[0]->v.i);  /* -0 - X -> -X */
            (*node)->v.p[0] = (*node)->v.p[1];
            (*node)->v.p[1] = NULL;
            (*node)->nodetype = en_fnegd;
            return;
        }
        if (fetchdouble(ep->v.p[1], &dval) && dbl_zero(&dval) > 0) {
            *node = ep->v.p[0];         /* X - +0 */
            (void) remlit(ep->v.p[1]->v.p[0]->v.i);
            return;
        }
        ref2_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon && ep->v.p[1]->nodetype == en_fcon)
            dooper(node);
        break;
    case en_fmuld:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (fetchdouble(ep->v.p[0], &dval) && dbl_is_one(&dval)) {
            *node = ep->v.p[1];         /* 1 * X */
            (void) remlit(ep->v.p[0]->v.p[0]->v.i);
            return;
        }
        if (fetchdouble(ep->v.p[1], &dval) && dbl_is_one(&dval)) {
            *node = ep->v.p[0];         /* X * 1 */
            (void) remlit(ep->v.p[1]->v.p[0]->v.i);
            return;
        }
        ref2_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon && ep->v.p[1]->nodetype == en_fcon)
            dooper(node);
        break;
    case en_fdivd:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        if (fetchdouble(ep->v.p[1], &dval) && dbl_is_one(&dval)) {
            *node = ep->v.p[0];         /* X / 1 */
            (void) remlit(ep->v.p[1]->v.p[0]->v.i);
            return;
        }
        ref2_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon && ep->v.p[1]->nodetype == en_fcon)
            dooper(node);
        break;
    case en_fmodd:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        ref2_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon && ep->v.p[1]->nodetype == en_fcon)
            dooper(node);
        break;
    case en_cld:
    case en_clf:
        opt0(&(ep->v.p[0]));
        if (ep->v.p[0]->nodetype == en_icon)
            dooper(node);
        break;
    case en_cdl:
    case en_cfl:
        opt0(&(ep->v.p[0]));
        ref_double(ep);
        if (ep->v.p[0]->nodetype == en_fcon)
            dooper(node);
        break;
    /*
     * Operators opt0 does not fold itself: still optimize the operands.
     * Without this nothing under an unsigned multiply was folded --
     * (T[0] + u) * m indexed T with moveq #0 / asl.l #2 (Mbed TLS
     * bignum montmul, every limb).  Not the en_ll and en_ull operators:
     * opt0's folds assume 32-bit operands (SHA-512 broke).
     */
    case en_umul:
    case en_uadd:
    case en_usub:
    case en_asuadd:
    case en_asusub:
    case en_aseor:
        opt0(&(ep->v.p[0]));
        opt0(&(ep->v.p[1]));
        break;
    default:
        break;
    }
}

long
xfold(node)

/*
 * xfold will remove constant nodes and return the values to the calling
 * routines.
 */
    struct enode   *node;
{
    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        return node->v.i;
    case en_add:
        return xfold(node->v.p[0]) + xfold(node->v.p[1]);
    case en_sub:
        return xfold(node->v.p[0]) - xfold(node->v.p[1]);
    case en_mul:
        if (node->v.p[0]->nodetype == en_icon)
            return icon_mul(xfold(node->v.p[1]), node->v.p[0]->v.i);
        else if (node->v.p[1]->nodetype == en_icon)
            return icon_mul(xfold(node->v.p[0]), node->v.p[1]->v.i);
        else
            return 0;
    case en_uminus:
        return -xfold(node->v.p[0]);
    case en_lsh:
    case en_rsh:
    case en_div:
    case en_mod:
    case en_umod:
    case en_asadd:
    case en_assub:
    case en_asmul:
    case en_asdiv:
    case en_asmod:
    case en_asumul:
    case en_asudiv:
    case en_asumod:
    case en_and:
    case en_land:
    case en_or:
    case en_lor:
    case en_xor:
    case en_asand:
    case en_asor:
    case en_void:
    case en_fcall:
    case en_assign:
        fold_const(&node->v.p[0]);
        fold_const(&node->v.p[1]);
        return 0;
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:
        fold_const(&node->v.p[0]);
        fold_const(&node->v.p[1]);
        return 0;
    case en_fnegd:
    case en_fnegs:
    case en_d_ref:
    case en_f_ref:
        fold_const(&node->v.p[0]);
        return 0;
    case en_b_ref:
    case en_ub_ref:
    case en_w_ref:
    case en_uw_ref:
    case en_l_ref:
    case en_ul_ref:
    case en_ll_ref:
    case en_ull_ref:
    case en_m_ref:
    case en_compl:
    case en_not:
        fold_const(&node->v.p[0]);
        return 0;
    }
    return 0;
}

void
fold_const(node)

/*
 * Disabled: legacy fold_const merged xfold(lvalue) sums into neighbouring
 * en_icon nodes (393216 poison on struct member addresses).  opt0() still
 * folds pure icon trees safely.
 */
    struct enode  **node;
{
    (void)node;
}

void
opt4(node)

/*
 * apply all constant optimizations.
 *
 * Skip when Optimize is off (-n).  Use OPT_REF: named Options.Optimize can
 * collapse to (Options+0) under ac-self, but keep the same field.  #if
 * evaluation does not use opt4 - see intexpr() which always calls opt0.
 */
    struct enode  **node;
{
    if (!OPT_REF(OPT_OFF_Optimize))
        return;
    opt0(node);
    fold_const(node);
    opt0(node);
}
