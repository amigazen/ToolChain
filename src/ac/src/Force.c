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
 * $Log:	Force.c,v $
 * Revision 3.33  90/04/05  23:04:41  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:23:44  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/* Force.c - Performs type conversions for binary and assignment ops
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

extern TYP stdint;
extern TYP stdunsigned;
extern TYP stdlonglong;
extern TYP stdulonglong;
extern TYP stdchar;
extern TYP stdshort;
extern TYP stdstring;
extern TYP stdfunc;
extern TYP stdfloat;
extern TYP stddouble;

/* Integer promotion function - promotes char/short to int/unsigned int */
TYP *integer_promote(TYP *tp, struct enode **node)
{
    if (tp == NULL)
        return NULL;

    switch (tp->type) {
    case bt_char:
        if (node != NULL && *node != NULL) {
            *node = makenode(en_cbl, *node, NULL);
            (*node)->signedflag = 1;
        }
        return &stdint;
    case bt_bool:
        if (node != NULL && *node != NULL) {
            *node = makenode(en_cbl, *node, NULL);
            (*node)->signedflag = 1;
        }
        return &stdint;
    case bt_uchar:
        if (node != NULL && *node != NULL) {
            *node = makenode(en_cbl, *node, NULL);
            (*node)->signedflag = 0;
        }
        return &stdunsigned;
    case bt_short:
        if (node != NULL && *node != NULL) {
            *node = makenode(en_cwl, *node, NULL);
            (*node)->signedflag = 1;
        }
        return &stdint;
    case bt_ushort:
        if (node != NULL && *node != NULL) {
            *node = makenode(en_cwl, *node, NULL);
            (*node)->signedflag = 0;
        }
        return &stdunsigned;
    default:
        return tp;  /* No promotion needed */
    }
}

/* Array used as an rvalue is a pointer to the first element. */
TYP *array_decay(TYP *tp, struct enode **node)
{
    TYP            *np;

    if (tp == NULL)
        return NULL;
    if (tp->type != bt_pointer || tp->val_flag == 0)
        return tp;
    np = copy_type(tp);
    np->val_flag = 0;
    np->size = 4;
    (void)node;
    return np;
}

/* Usual arithmetic conversions - implements ANSI C conversion rules */
TYP *usual_arithmetic_conversions(TYP *tp1, TYP *tp2, struct enode **node1, struct enode **node2)
{
    /* First apply integer promotion to both operands */
    tp1 = integer_promote(tp1, node1);
    tp2 = integer_promote(tp2, node2);

    if (tp1 == NULL)
        return tp2;
    if (tp2 == NULL)
        return tp1;
    
    /* If either operand is floating point, convert to floating point */
    if (tp1->type == bt_double || tp2->type == bt_double) {
        if (tp1->type != bt_double) {
            if (node1 != NULL && *node1 != NULL) {
                *node1 = makenode(en_cld, *node1, NULL);
                (*node1)->signedflag = 1;
            }
        }
        if (tp2->type != bt_double) {
            if (node2 != NULL && *node2 != NULL) {
                *node2 = makenode(en_cld, *node2, NULL);
                (*node2)->signedflag = 1;
            }
        }
        return &stddouble;
    }
    
    if (tp1->type == bt_float || tp2->type == bt_float) {
        if (tp1->type != bt_float) {
            if (node1 != NULL && *node1 != NULL) {
                *node1 = makenode(en_clf, *node1, NULL);
                (*node1)->signedflag = 1;
            }
        }
        if (tp2->type != bt_float) {
            if (node2 != NULL && *node2 != NULL) {
                *node2 = makenode(en_clf, *node2, NULL);
                (*node2)->signedflag = 1;
            }
        }
        return &stdfloat;
    }
    
    /* Both operands are now integer types after promotion */
    /* If both are unsigned, result is unsigned */
    if ((tp1->type == bt_unsigned || tp1->type == bt_ulong || tp1->type == bt_ulonglong) && 
        (tp2->type == bt_unsigned || tp2->type == bt_ulong || tp2->type == bt_ulonglong)) {
        if (tp1->type == bt_ulonglong || tp2->type == bt_ulonglong) {
            return &stdulonglong;
        }
        return &stdunsigned;
    }
    
    /* If one is unsigned and the other is signed, convert to unsigned */
    if ((tp1->type == bt_unsigned || tp1->type == bt_ulong || tp1->type == bt_ulonglong) || 
        (tp2->type == bt_unsigned || tp2->type == bt_ulong || tp2->type == bt_ulonglong)) {
        if (tp1->type == bt_long) {
            if (node1 != NULL) {
                *node1 = makenode(en_cld, *node1, NULL);
                (*node1)->signedflag = 0;
            }
        }
        if (tp1->type == bt_longlong) {
            if (node1 != NULL) {
                *node1 = makenode(en_clll, *node1, NULL);
                (*node1)->signedflag = 0;
            }
        }
        if (tp2->type == bt_long) {
            if (node2 != NULL) {
                *node2 = makenode(en_cld, *node2, NULL);
                (*node2)->signedflag = 0;
            }
        }
        if (tp2->type == bt_longlong) {
            if (node2 != NULL) {
                *node2 = makenode(en_clll, *node2, NULL);
                (*node2)->signedflag = 0;
            }
        }
        if (tp1->type == bt_ulonglong || tp2->type == bt_ulonglong) {
            return &stdulonglong;
        }
        return &stdunsigned;
    }
    
    /* Both are signed, result is signed */
    if (tp1->type == bt_longlong || tp2->type == bt_longlong) {
        return &stdlonglong;
    }
    return &stdint;
}

extern int          isscalar();
extern void         error();

void
conv_signed( node, cmd )
    struct enode    **node;
    enum e_node     cmd;
{
    if (node != NULL && *node != NULL) {
        *node = makenode( cmd, *node, NULL );
        (*node)->signedflag = 1;
    }
}

void
conv_unsigned( node, cmd )
    struct enode    **node;
    enum e_node     cmd;
{
    if (node != NULL && *node != NULL) {
        *node = makenode( cmd, *node, NULL );
        (*node)->signedflag = 0;
    }
}


/*
 * Conversions with no inline or mathieee form go through C helpers in
 * crt/ac_ieeec.c (crt/ac_ieee.lib, both runtimes): 64-bit integers to and
 * from double, and unsigned long to and from double (.Fl2d / .Fd2l are
 * signed, so 2^31 and up would wrap).  The node becomes a call, built as
 * Expr.c builds one; float goes through double.
 */
extern SYM     *gsearch();
extern char    *xalloc();

static void
conv_call(node, name, argsize, retsize)
    struct enode  **node;
    char           *name;
    int             argsize, retsize;
{
    SYM            *sp;
    struct enode   *fn, *args;

    if (node == NULL || *node == NULL)
        return;
    sp = gsearch(name);
    if (sp == NULL) {
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = &stdfunc;
        sp->name = name;
        sp->storage_class = sc_external;
        insert(sp, &gsyms);
        --global_flag;
    }
    sp->value.i = 1;            /* referenced: XREF it */
    fn = makenode(en_nacon, sp->name, NULL);
    fn->constflag = 1;
    args = makenode(en_info, makenode(en_void, *node, NULL),
                    makenode((*node)->nodetype, NULL, NULL));
    *node = makenode(en_fcall, fn, args);
    (*node)->size = retsize;
    if (argsize > maxparmsize)
        maxparmsize = argsize;
}

/* 64-bit or unsigned long integer -> double (8) or float (4) */
static void
int_to_real(node, tp, size)
    struct enode  **node;
    TYP            *tp;
    int             size;
{
    if (tp->type == bt_longlong)
        conv_call(node, "__ac_lltod", 8, 8);
    else if (tp->type == bt_ulonglong)
        conv_call(node, "__ac_ulltod", 8, 8);
    else
        conv_call(node, "__ac_ultod", 4, 8);
    if (size == 4)
        conv_signed(node, en_cdf);
}

/* double or float -> 64-bit or unsigned long integer type tp */
static void
real_to_int(node, tp, from)
    struct enode  **node;
    TYP            *tp, *from;
{
    if (from->type == bt_float)
        conv_signed(node, en_cfd);
    if (tp->type == bt_longlong)
        conv_call(node, "__ac_dtoll", 8, 8);
    else if (tp->type == bt_ulonglong)
        conv_call(node, "__ac_dtoull", 8, 8);
    else
        conv_call(node, "__ac_dtoul", 8, 4);
}

#define IS_FP(t)    ((t)->type == bt_float || (t)->type == bt_double)
#define IS_WIDE(t)  ((t)->type == bt_longlong || (t)->type == bt_ulonglong)

/*
 * C99 _Complex.  A complex value is a struct {T re; T im;} (Decl.c
 * complex_type); every operation is a call of a crt/ac_complex.c helper
 * on double _Complex values, converted back to float _Complex where the
 * operands were all float.  The helpers return in registers (FC_CPLX).
 */
extern TYP     *complex_type();
TYP            *asforcefit();
extern long     floatlit();
extern TYP     *deref();

/* a struct-valued argument: en_m_ref(address, size), as parmlist makes */
static struct enode *
cplx_arg(node, tp)
    struct enode   *node;
    TYP            *tp;
{
    if (node->nodetype != en_m_ref)
        node = makenode(en_m_ref, node,
                        makenode(en_icon, (long) type_size(tp), NULL));
    return node;
}

static struct enode *
helper_call(name, args, nargs, argbytes, retsize, cplx)
    char           *name;
    struct enode  **args;
    int             nargs, argbytes, retsize, cplx;
{
    SYM            *sp;
    struct enode   *fn, *list, *marks, *call;
    int             i;

    sp = gsearch(name);
    if (sp == NULL) {
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = &stdfunc;
        sp->name = name;
        sp->storage_class = sc_external;
        insert(sp, &gsyms);
        --global_flag;
    }
    sp->value.i = 1;
    fn = makenode(en_nacon, sp->name, NULL);
    fn->constflag = 1;
    list = NULL;
    marks = NULL;
    for (i = 0; i < nargs; i++) {       /* last argument first, as parmlist */
        list = makenode(en_void, args[i], list);
        marks = makenode(args[i]->nodetype, NULL, marks);
    }
    call = makenode(en_fcall, fn, makenode(en_info, list, marks));
    call->size = retsize;
    if (cplx)
        call->signedflag = FC_CPLX;
    if (argbytes > maxparmsize)
        maxparmsize = argbytes;
    return call;
}

static struct enode *
dconst(v)
    double          v;
{
    struct enode   *ep;

    ep = makenode(en_labcon, floatlit(v), NULL);
    deref(&ep, &stddouble);
    return ep;
}

/* is tp a real or integer type a complex value can be made from */
static int
cplx_arith(tp)
    TYP            *tp;
{
    switch (tp->type) {
    case bt_char: case bt_uchar: case bt_short: case bt_ushort:
    case bt_long: case bt_unsigned: case bt_ulong: case bt_enum:
    case bt_bool: case bt_longlong: case bt_ulonglong:
    case bt_float: case bt_double:
        return 1;
    }
    return IS_CPLX(tp);
}

/*
 * Convert *node from type 'from' to type 'to', one of them complex
 * (C99 6.3.1.6, 6.3.1.7).  Returns to, or NULL on a mismatch.
 */
TYP            *
cplx_conv(node, to, from)
    struct enode  **node;
    TYP            *to, *from;
{
    struct enode   *a[2];

    if (node == NULL || *node == NULL)
        return to;
    if (!cplx_arith(to) || !cplx_arith(from)) {
        error(ERR_MISMATCH, NULL);
        return NULL;
    }
    if (IS_CPLX(to)) {
        if (IS_CPLX(from)) {
            if (to->cplx == from->cplx)
                return to;
            a[0] = cplx_arg(*node, from);
            if (to->cplx == 2)
                *node = helper_call("__ac_ftoz", a, 1, 8, 16, 1);
            else
                *node = helper_call("__ac_ztof", a, 1, 16, 8, 1);
            return to;
        }
        if (from->type != bt_double)
            asforcefit(NULL, &stddouble, node, from);
        a[0] = *node;
        a[1] = dconst(0.0);
        *node = helper_call("__ac_zmake", a, 2, 16, 16, 1);
        if (to->cplx == 1) {
            a[0] = cplx_arg(*node, complex_type(2));
            *node = helper_call("__ac_ztof", a, 1, 16, 8, 1);
        }
        return to;
    }
    /* complex -> real: the real part; -> _Bool: z != 0 */
    if (from->cplx == 1)
        cplx_conv(node, complex_type(2), from);
    a[0] = cplx_arg(*node, complex_type(2));
    if (to->type == bt_bool) {
        *node = helper_call("__ac_ztest", a, 1, 16, 4, 0);
        return to;
    }
    *node = helper_call("__ac_zre", a, 1, 16, 8, 0);
    if (to->type != bt_double)
        asforcefit(NULL, to, node, &stddouble);
    return to;
}

/* the truth value of a complex expression (if (z), z && w, !z): z != 0 */
void
cplx_truth(node, tp)
    struct enode  **node;
    TYP            *tp;
{
    struct enode   *a[1];

    if (tp->cplx == 1)
        cplx_conv(node, complex_type(2), tp);
    a[0] = cplx_arg(*node, complex_type(2));
    *node = helper_call("__ac_ztest", a, 1, 16, 4, 0);
}

/* real kind for the result: 1 float, 2 double (C99 6.3.1.8) */
static int
cplx_kind(tp)
    TYP            *tp;
{
    if (IS_CPLX(tp))
        return tp->cplx;
    return (tp->type == bt_double || tp->type == bt_longlong
            || tp->type == bt_ulonglong) ? 2 : 1;
}

/*
 * c ? a : b with a complex arm: convert both arms to the common
 * complex type (C99 6.5.15) and return it.
 */
TYP            *
cplx_cond(node1, tp1, node2, tp2)
    struct enode  **node1, **node2;
    TYP            *tp1, *tp2;
{
    TYP            *zt;
    int             kind;

    if (!cplx_arith(tp1) || !cplx_arith(tp2)) {
        error(ERR_MISMATCH, NULL);
        return tp1;
    }
    kind = cplx_kind(tp1);
    if (cplx_kind(tp2) > kind)
        kind = cplx_kind(tp2);
    zt = complex_type(kind);
    if (!IS_CPLX(tp1) || tp1->cplx != kind)
        cplx_conv(node1, zt, tp1);
    if (!IS_CPLX(tp2) || tp2->cplx != kind)
        cplx_conv(node2, zt, tp2);
    return zt;
}

/*
 * z1 op z2 with at least one complex operand: op is '+', '-', '*', '/',
 * '=' (==) or '!' (!=).  Returns the result type (int for == / !=).
 */
TYP            *
cplx_binop(op, node1, tp1, node2, tp2)
    int             op;
    struct enode  **node1, **node2;
    TYP            *tp1, *tp2;
{
    TYP            *zt;
    struct enode   *a[2];
    char           *name;
    int             kind;

    if (!cplx_arith(tp1) || !cplx_arith(tp2)) {
        error(ERR_MISMATCH, NULL);
        return tp1;
    }
    kind = cplx_kind(tp1);
    if (cplx_kind(tp2) > kind)
        kind = cplx_kind(tp2);
    zt = complex_type(2);
    if (cplx_conv(node1, zt, tp1) == NULL || cplx_conv(node2, zt, tp2) == NULL)
        return tp1;
    a[0] = cplx_arg(*node1, zt);
    a[1] = cplx_arg(*node2, zt);
    switch (op) {
    case '+': name = "__ac_zadd"; break;
    case '-': name = "__ac_zsub"; break;
    case '*': name = "__ac_zmul"; break;
    case '/': name = "__ac_zdiv"; break;
    case '=':
    case '!':
        *node1 = helper_call("__ac_zeq", a, 2, 32, 4, 0);
        if (op == '!')
            *node1 = makenode(en_not, *node1, NULL);
        return &stdint;
    default:
        error(ERR_MISMATCH, NULL);
        return tp1;
    }
    *node1 = helper_call(name, a, 2, 32, 16, 1);
    if (kind == 1) {
        cplx_conv(node1, complex_type(1), zt);
        return complex_type(1);
    }
    return zt;
}

/* -z */
TYP            *
cplx_neg(node, tp)
    struct enode  **node;
    TYP            *tp;
{
    TYP            *zt;
    struct enode   *a[1];

    zt = complex_type(2);
    cplx_conv(node, zt, tp);
    a[0] = cplx_arg(*node, zt);
    *node = helper_call("__ac_zneg", a, 1, 16, 16, 1);
    if (tp->cplx == 1)
        cplx_conv(node, tp, zt);
    return tp;
}

/* __builtin_creal / __builtin_cimag: a part of z, as a double */
struct enode   *
cplx_part(node, tp, imag)
    struct enode   *node;
    TYP            *tp;
    int             imag;
{
    struct enode   *a[1];
    TYP            *zt;

    zt = complex_type(2);
    if (!IS_CPLX(tp)) {
        /* a real: its value, or 0 */
        if (imag)
            return dconst(0.0);
        if (tp->type != bt_double)
            asforcefit(NULL, &stddouble, &node, tp);
        return node;
    }
    cplx_conv(&node, zt, tp);
    a[0] = cplx_arg(node, zt);
    return helper_call(imag ? "__ac_zim" : "__ac_zre", a, 1, 16, 8, 0);
}

/* __builtin_complex(re, im): a double _Complex from two reals */
struct enode   *
cplx_make(re, tpr, im, tpi)
    struct enode   *re, *im;
    TYP            *tpr, *tpi;
{
    struct enode   *a[2];

    if (tpr->type != bt_double)
        asforcefit(NULL, &stddouble, &re, tpr);
    if (tpi->type != bt_double)
        asforcefit(NULL, &stddouble, &im, tpi);
    a[0] = re;
    a[1] = im;
    return helper_call("__ac_zmake", a, 2, 16, 16, 1);
}

/*
 * Widen a 32-bit-or-narrower integer (or pointer) node to 64 bits.
 * Narrow types first become a 32-bit long (en_cbl / en_cwl), then
 * en_clll sign-extends or en_cull zero-extends into the high longword.
 * 64-bit, float and double sources are left alone.
 */
void
widen_ll(node, tp)
    struct enode  **node;
    TYP            *tp;
{
    if (node == NULL || *node == NULL || tp == NULL)
        return;
    switch (tp->type) {
    case bt_char:
        conv_signed(node, en_cbl);
        conv_signed(node, en_clll);
        break;
    case bt_uchar:
    case bt_bool:
        conv_unsigned(node, en_cbl);
        conv_unsigned(node, en_cull);
        break;
    case bt_short:
        conv_signed(node, en_cwl);
        conv_signed(node, en_clll);
        break;
    case bt_ushort:
        conv_unsigned(node, en_cwl);
        conv_unsigned(node, en_cull);
        break;
    case bt_long:
    case bt_enum:
        conv_signed(node, en_clll);
        break;
    case bt_unsigned:
    case bt_ulong:
    case bt_pointer:
        conv_unsigned(node, en_cull);
        break;
    }
}

/*
 * An explicit cast to char, unsigned char, short or unsigned short from an
 * integer of another width or signedness.  The value must be converted
 * where the cast is, because later widening looks at the node, not the
 * type: (unsigned long)(unsigned char)c sign-extended the signed char load
 * and (unsigned char)i kept all 32 bits of i.  The result is an en_cbl /
 * en_cwl that leaves the converted value as a 32-bit long with the cast's
 * signedness.  Constants are folded.  Returns 0 if tp2 is not an integer.
 */
static int
cast_narrow(node, tp1, tp2)
    struct enode  **node;
    TYP            *tp1, *tp2;
{
    int             to_size, to_signed, from_size, from_signed;
    long            v;

    if (node == NULL || *node == NULL)
        return 0;
    to_size = (tp1->type == bt_char || tp1->type == bt_uchar) ? 1 : 2;
    to_signed = (tp1->type == bt_char || tp1->type == bt_short);
    switch (tp2->type) {
    case bt_char:
    case bt_bool:
        from_size = 1;
        from_signed = 1;
        break;
    case bt_uchar:
        from_size = 1;
        from_signed = 0;
        break;
    case bt_short:
        from_size = 2;
        from_signed = 1;
        break;
    case bt_ushort:
        from_size = 2;
        from_signed = 0;
        break;
    case bt_enum:
    case bt_long:
        from_size = 4;
        from_signed = 1;
        break;
    case bt_unsigned:
    case bt_pointer:
        from_size = 4;
        from_signed = 0;
        break;
    case bt_longlong:
    case bt_ulonglong:
        from_size = 8;
        from_signed = 0;
        break;
    default:
        return 0;
    }
    /*
     * Widening keeps the value unless a signed value becomes unsigned
     * ((unsigned short)(signed char)-4 is 65532); the same type needs
     * nothing.
     */
    if ((from_size < to_size && (to_signed || !from_signed))
        || (from_size == to_size && from_signed == to_signed))
        return 1;
    if ((*node)->nodetype == en_icon && from_size != 8) {
        v = (*node)->v.i;
        if (to_size == 1)
            v = to_signed ? (long) ((v & 0xFFL) ^ 0x80L) - 0x80L : (v & 0xFFL);
        else
            v = to_signed ? (long) ((v & 0xFFFFL) ^ 0x8000L) - 0x8000L : (v & 0xFFFFL);
        *node = makenode(en_icon, v, NULL);
        return 1;
    }
    if (from_size == 8)
        *node = makenode(en_llcl, *node, NULL);
    if (to_signed)
        conv_signed(node, to_size == 1 ? en_cbl : en_cwl);
    else
        conv_unsigned(node, to_size == 1 ? en_cbl : en_cwl);
    return 1;
}

/* C99 6.3.1.2: conversion to _Bool is a comparison with zero */
static void
to_bool(node, tp)
    struct enode  **node;
    TYP            *tp;
{
    struct enode   *zero;
    extern TYP     *forcefit();

    if (node == NULL || *node == NULL)
        return;
    switch ((*node)->nodetype) {
    case en_eq: case en_ne: case en_lt: case en_le: case en_gt: case en_ge:
    case en_ult: case en_ule: case en_ugt: case en_uge:
    case en_not: case en_land: case en_lor:
        return;                 /* 0 or 1 already */
    case en_icon:
        if ((*node)->size != 8) {
            *node = makenode(en_icon, U32((*node)->v.i) != 0 ? 1L : 0L, NULL);
            (*node)->constflag = 1;
            return;
        }
        break;
    }
    zero = makenode(en_icon, 0L, NULL);
    zero->constflag = 1;
    if (tp->type != bt_func && tp->type != bt_ifunc)
        (void) forcefit(node, tp, &zero, &stdint);
    *node = makenode(en_ne, *node, zero);
}

/*
 * asforcefit will coerce the nodes passed into compatable types and return
 * the type of the resulting expression.
 * 
 * NOTE: This routine is only called during assignment statements. It is
 * supposed to make ival = dval a type mismatch instead of promoting ival to
 * a double. e.g. ival*dval and dval*ival
 * 
 */

TYP            *
asforcefit(node1, tp1, node2, tp2)
    struct enode  **node1, **node2;
    TYP            *tp1, *tp2;
{
    if (tp1 == NULL || tp2 == NULL)
        return (tp1 != NULL) ? tp1 : tp2;

    /*
     * Cast of a function designator: it decays to a pointer (C89 3.2.2.1),
     * whose value the en_nacon node already is, so (ULONG) func and
     * (APTR) func just take the target type - library function tables,
     * ROMTags and jump tables do this.
     */
    if (node1 == NULL && (tp2->type == bt_func || tp2->type == bt_ifunc)
        && (tp1->type == bt_pointer || tp1->type == bt_long
            || tp1->type == bt_unsigned)
        && type_size(tp1) == 4)
        return tp1;

    /* C99 _Complex on either side */
    if (IS_CPLX(tp1) || IS_CPLX(tp2)) {
        if (IS_CPLX(tp1) && IS_CPLX(tp2) && tp1->cplx == tp2->cplx)
            return tp1;
        cplx_conv(node2, tp1, tp2);
        return tp1;
    }

    /* 64-bit and unsigned long <-> floating point: helper calls */
    if (IS_FP(tp1) && (IS_WIDE(tp2) || tp2->type == bt_unsigned
                       || tp2->type == bt_ulong)) {
        int_to_real(node2, tp2, tp1->type == bt_float ? 4 : 8);
        return tp1;
    }
    if (IS_FP(tp2) && (IS_WIDE(tp1) || tp1->type == bt_unsigned
                       || tp1->type == bt_ulong)) {
        real_to_int(node2, tp1, tp2);
        return tp1;
    }

    /* node1 is NULL only for a cast (Expr.c); assignments store narrow. */
    if (node1 == NULL
        && (tp1->type == bt_char || tp1->type == bt_uchar
            || tp1->type == bt_short || tp1->type == bt_ushort)
        && cast_narrow(node2, tp1, tp2))
        return tp1;

    /*
     * An assignment, initializer or return that narrows long long takes
     * the low 32 bits: the store would otherwise use the first (most
     * significant) byte or word of the 8-byte value.
     */
    if (node1 != NULL && IS_WIDE(tp2)
        && (tp1->type == bt_char || tp1->type == bt_uchar
            || tp1->type == bt_short || tp1->type == bt_ushort)) {
        *node2 = makenode(en_llcl, *node2, NULL);
        return tp1;
    }

    switch (tp1->type) {
    case bt_bool:
        if (tp2->type == bt_bool)
            return tp1;
        if (isscalar(tp2) || tp2->type == bt_enum || tp2->type == bt_pointer
            || tp2->type == bt_func || tp2->type == bt_ifunc || IS_FP(tp2)) {
            to_bool(node2, tp2);
            /* a cast: the value is an int, 0 or 1 */
            return node1 == NULL ? &stdint : tp1;
        }
        break;
    case bt_char:
        switch (tp2->type) {
        case bt_char:
        case bt_short:
        case bt_enum:
        case bt_long:
        case bt_longlong:
        case bt_bool:
            return( tp1 );
        case bt_uchar:
        case bt_ushort:
        case bt_unsigned:
        case bt_ulonglong:
            return( tp1 );
        case bt_float:
            conv_signed( node2, en_cfl );
            return( tp1 );
        case bt_double:
            conv_signed( node2, en_cdl );
            return( tp1 );
        }
        break;
    case bt_uchar:
        switch (tp2->type) {
        case bt_char:
        case bt_short:
        case bt_enum:
        case bt_long:
        case bt_longlong:
        case bt_bool:
            return( tp1 );
        case bt_uchar:
        case bt_ushort:
        case bt_unsigned:
        case bt_ulonglong:
            return( tp1 );
        case bt_float:
            conv_unsigned( node2, en_cfl );
            return( tp1 );
        case bt_double:
            conv_unsigned( node2, en_cdl );
            return( tp1 );
        }
        break;
    case bt_ushort:
        switch (tp2->type) {
        case bt_char:
        case bt_bool:
            conv_signed( node2, en_cbl );
            return( tp1 );
        case bt_uchar:
            conv_unsigned( node2, en_cbl );
            return( tp1 );
        case bt_ushort:
        case bt_short:
        case bt_enum:
        case bt_long:
        case bt_unsigned:
        case bt_longlong:
        case bt_ulonglong:
            return( tp1 );
        case bt_float:
            conv_unsigned( node2, en_cfl );
            return( tp1 );
        case bt_double:
            conv_unsigned( node2, en_cdl );
            return( tp1 );
        }
        break;
    case bt_short:
        switch (tp2->type) {
        case bt_char:
        case bt_bool:
            conv_signed( node2, en_cbl );
            return( tp1 );
        case bt_uchar:
            conv_unsigned( node2, en_cbl );
            return( tp1 );
        case bt_ushort:
        case bt_short:
        case bt_enum:
        case bt_long:
        case bt_unsigned:
        case bt_longlong:
        case bt_ulonglong:
            return( tp1 );
        case bt_float:
            conv_signed( node2, en_cfl );
            return( tp1 );
        case bt_double:
            conv_signed( node2, en_cdl );
            return( tp1 );
        }
        break;
    case bt_enum:
    case bt_long:
        switch (tp2->type) {
        case bt_pointer:
        case bt_unsigned:
        case bt_long:
        case bt_enum:
        case bt_ifunc:
        case bt_func:
            /*
             * (void)times -- void is a 4-byte long here; a function
             * designator decays to a pointer and the cast discards it.
             */
            return( tp1 );
        case bt_longlong:
        case bt_ulonglong:
            /*
             * Truncate to low 32 bits.  Without this, (long)ll kept the
             * 64-bit node and the callee read the BE high word (0).
             */
            if (node2 != NULL && *node2 != NULL)
                *node2 = makenode(en_llcl, *node2, NULL);
            return( tp1 );
        case bt_char:
        case bt_bool:
            conv_signed( node2, en_cbl );
            return( tp1 );
        case bt_uchar:
            conv_unsigned( node2, en_cbl );
            return( tp1 );
        case bt_short:
            conv_signed( node2, en_cwl );
            return( tp1 );
        case bt_ushort:
            conv_unsigned( node2, en_cwl );
            return( tp1 );
        case bt_float:
            conv_signed( node2, en_cfl );
            return( tp1 );
        case bt_double:
            conv_signed( node2, en_cdl );
            return( tp1 );
        }
        break;
    case bt_pointer:
        if (IS_WIDE(tp2)) {
            if (node2 != NULL && *node2 != NULL)
                *node2 = makenode(en_llcl, *node2, NULL);
            return tp1;
        }
        if (isscalar(tp2) || tp2->type == bt_pointer || tp2->type == bt_enum)
            return tp1;
        if (tp2->type == bt_ifunc || tp2->type == bt_func)
            return tp1;
        break;
    case bt_unsigned:
        if (tp2->type == bt_longlong || tp2->type == bt_ulonglong) {
            if (node2 != NULL && *node2 != NULL)
                *node2 = makenode(en_llcul, *node2, NULL);
            return tp1;
        }
        if (tp2->type == bt_double) {
            conv_unsigned(node2, en_cdl);
            return tp1;
        }
        if (tp2->type == bt_float) {
            conv_unsigned(node2, en_cfl);
            return tp1;
        }
        /* enum is a 4-byte int here: (unsigned)e, unsigned u = e. */
        if (isscalar(tp2) || tp2->type == bt_pointer || tp2->type == bt_enum)
            return tp1;
        break;
    case bt_longlong:
    case bt_ulonglong:
        if (tp2->type == bt_longlong || tp2->type == bt_ulonglong)
            return tp1;
        if (isscalar(tp2) || tp2->type == bt_pointer || tp2->type == bt_enum) {
            widen_ll(node2, tp2);
            return tp1;
        }
        break;
    case bt_union:
    case bt_struct:
        if (tp1->type == tp2->type)
            return (tp1);
        break;
    case bt_float:
        if (tp1->type == tp2->type)
            return (tp1);
        if (tp2->type != bt_double)
            conv_signed( node2, en_clf );
        else
            conv_signed( node2, en_cdf );
        return (tp1);
        break;
    case bt_double:
        switch (tp2->type) {
        case bt_double:
            return (tp1);
        case bt_float:
            conv_signed( node2, en_cfd );
            return (tp1);
        case bt_long:
        case bt_enum:
            conv_signed( node2, en_cld );
            return (tp1);
        case bt_unsigned:
            /* (double)ULONG -- .Fl2d is signed; values >= 2^31 wrap. */
            conv_unsigned( node2, en_cld );
            return (tp1);
        case bt_char:
        case bt_bool:
        case bt_short:
            conv_signed( node2, en_cld );
            return (tp1);
        case bt_uchar:
        case bt_ushort:
            conv_unsigned( node2, en_cld );
            return (tp1);
        }
        break;
    }
    error(ERR_MISMATCH, NULL);
    return tp1;
}

/*
 * Convert one operand of a mixed arithmetic expression to double (size 8)
 * or float (size 4).  Without this, double * int read the int's memory as
 * a double.  64-bit and unsigned long operands go through C helpers.
 */
static void
to_real(node, tp, size)
    struct enode  **node;
    TYP            *tp;
    int             size;
{
    if (tp == NULL)
        return;
    switch (tp->type) {
    case bt_double:
        if (size == 4)
            conv_signed(node, en_cdf);
        break;
    case bt_float:
        if (size == 8)
            conv_signed(node, en_cfd);
        break;
    case bt_char:
    case bt_short:
    case bt_long:
    case bt_enum:
    case bt_bool:
        conv_signed(node, size == 8 ? en_cld : en_clf);
        break;
    case bt_uchar:
    case bt_ushort:
        conv_unsigned(node, size == 8 ? en_cld : en_clf);
        break;
    case bt_unsigned:
    case bt_ulong:
    case bt_longlong:
    case bt_ulonglong:
        int_to_real(node, tp, size);
        break;
    }
}

/*
 * forcefit will coerce the nodes passed into compatable types and return the
 * type of the resulting expression.
 */

TYP            *
forcefit(node1, tp1, node2, tp2)
    struct enode  **node1, **node2;
    TYP            *tp1, *tp2;
{
    if (tp1 == NULL || tp2 == NULL)
        return (tp1 != NULL) ? tp1 : tp2;

    /* Handle special cases first */
    if (tp1->type == bt_pointer) {
        if (isscalar(tp2) || tp2->type == bt_pointer)
            return tp1;
        if (tp2->type == bt_ifunc || tp2->type == bt_func)
            return tp1;
        error(ERR_MISMATCH, NULL);
        return tp1;
    }
    
    if (tp2->type == bt_pointer) {
        if (isscalar(tp1))
            return tp2;
        if (tp1->type == bt_ifunc || tp1->type == bt_func)
            return tp2;
        error(ERR_MISMATCH, NULL);
        return tp2;
    }
    
    if (tp1->type == bt_union || tp1->type == bt_struct) {
        if (tp1->type == tp2->type)
            return tp1;
        error(ERR_MISMATCH, NULL);
        return tp1;
    }
    
    if (tp2->type == bt_union || tp2->type == bt_struct) {
        if (tp1->type == tp2->type)
            return tp2;
        error(ERR_MISMATCH, NULL);
        return tp2;
    }
    
    /* Apply array decay first */
    tp1 = array_decay(tp1, node1);
    tp2 = array_decay(tp2, node2);

    /*
     * Binary expression compatibility.  usual_arithmetic_conversions() rewrites
     * expression nodes and is not yet safe for every legacy parse path; use a
     * conservative result type until self-host bootstrap is stable.
     */
    if (tp1 == NULL || tp2 == NULL)
        return (tp1 != NULL) ? tp1 : tp2;
    if (tp1->type == bt_double || tp2->type == bt_double) {
        to_real(node1, tp1, 8);
        to_real(node2, tp2, 8);
        return &stddouble;
    }
    if (tp1->type == bt_float || tp2->type == bt_float) {
        to_real(node1, tp1, 4);
        to_real(node2, tp2, 4);
        return &stdfloat;
    }
    if (tp1->type == bt_longlong || tp1->type == bt_ulonglong
        || tp2->type == bt_longlong || tp2->type == bt_ulonglong) {
        /* C99 6.3.1.8: widen the 32-bit side; unsigned if either is. */
        if (tp1->type != bt_longlong && tp1->type != bt_ulonglong)
            widen_ll(node1, tp1);
        if (tp2->type != bt_longlong && tp2->type != bt_ulonglong)
            widen_ll(node2, tp2);
        if (tp1->type == bt_ulonglong || tp2->type == bt_ulonglong)
            return &stdulonglong;
        return &stdlonglong;
    }
    if (tp1->type == bt_unsigned || tp2->type == bt_unsigned ||
        tp1->type == bt_ulong || tp2->type == bt_ulong)
        return &stdunsigned;
    return &stdint;
}