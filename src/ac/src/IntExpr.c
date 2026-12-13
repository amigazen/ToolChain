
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
extern void    *remlit();

/*
 * 32-bit integer constant-expression value.  opt0 will not fold a
 * product outside +/-32767 (32*1024, STACK_NEEDED*2) so address
 * arithmetic stays (d16,An); data initializers and intexpr still
 * need the long result.
 */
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
    case en_cld:
    case en_cdl:
    case en_cfl:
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
            || !icon_const_value(node->v.p[1], &b))
            return 0;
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

long
intexpr()
{
    TYP            *tp;
    struct enode   *node;
    long            val;

    tp = exprnc(&node);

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
    tp = exprnc(&node);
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
        if (icon_const_value(node, &val)) {
            *hi = val < 0 ? -1L : 0L;
            return val;
        }
    }
    error(ERR_SYNTAX, NULL);
    return 0;
}

struct enode   *
addrexpr()
{
    TYP            *tp;
    struct enode   *node;

    tp = exprnc(&node);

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

double
floatexpr()
{
    TYP            *tp;
    int             lab;
    double         *ptr;
    struct enode   *node;

    tp = exprnc(&node);
    if (tp != NULL) {
        opt4(&node);

        if (node != NULL) {
            if (node->nodetype == en_icon)
                return((double) node->v.i);
            if (node->nodetype == en_fcon)
                return (node->v.f);
            if (node->nodetype == en_d_ref) {
                if (node->v.p[0]->nodetype == en_labcon) {
                    lab = node->v.p[0]->v.i;
                    ptr = (double *) remlit(lab);
                    if (ptr != NULL)
                        return (*ptr);
                }
            }
            /* 1.0f: a pooled single (OutCode.c floatlits) */
            if (node->nodetype == en_f_ref
                && node->v.p[0]->nodetype == en_labcon) {
                float          *fp;

                fp = (float *) remlit((int) node->v.p[0]->v.i);
                if (fp != NULL)
                    return ((double) *fp);
            }
        }
    }
    error(ERR_SYNTAX, NULL);
    return 0;
}
