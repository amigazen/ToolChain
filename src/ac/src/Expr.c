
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
 * $Log:	Expr.c,v $
 * Revision 3.33  90/04/04  23:19:19  lionel
 * Added recognition of unsigned *, /, and % operations.
 * 
 * Revision 3.32  90/02/03  16:23:29  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Expr.c
 * 
 * expression evaluation
 * 
 * This set of routines builds a parse tree for an expression. no code is
 * generated for the expressions during the build, this is the job of the
 * codegen module. for most purposes expression() is the routine to call. it
 * will allow all of the C operators. for the case where the comma operator
 * is not valid (function parameters for instance) call exprnc().
 * 
 * Each of the routines returns a pointer to a describing type structure. each
 * routine also takes one parameter which is a pointer to an expression node
 * by reference (address of pointer). the completed expression is returned in
 * this pointer. all routines return either a pointer to a valid type or NULL
 * if the hierarchy of the next operator is too low or the next symbol is not
 * part of an expression.
 */

/* 890926 (LDH) Removed forcefit() for && and || ops.  It generates irrelevant
 *              code.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"
extern int      warn_implicit;  /* GetSym.c */

TYP             stdint = {bt_long, 0, 0, 4, {0, 0}, 0, "int", 0};
TYP             stdunsigned = {bt_unsigned, 0, 0, 4, {0, 0}, 0, "unsigned", 0};
TYP             stdchar = {bt_char, 0, 0, 1, {0, 0}, 0, "char", 0};
TYP             stdlonglong = {bt_longlong, 0, 0, 8, {0, 0}, 0, "long long", 0};
TYP             stdulonglong = {bt_ulonglong, 0, 0, 8, {0, 0}, 0, "unsigned long long", 0};
TYP             stdbool = {bt_bool, 0, 0, 1, {0, 0}, 0, "_Bool", 0};
TYP             stdshort = {bt_short, 0, 0, 2, {0, 0}, 0, "short", 0};
TYP             stdstring = {bt_pointer, 1, 0, 4, {0, 0}, &stdchar, "string", 0};
TYP             stdfunc = {bt_func, 1, 0, 0, {0, 0}, &stdint, "func", 0};
TYP             stdfloat = {bt_float, 0, 0, 4, {0, 0}, 0, "float", 0};
TYP             stddouble = {bt_double, 0, 0, 8, {0, 0}, 0, "double", 0};
static TYP      stdvoidty = {bt_void, 0, 0, 0, {0, 0}, 0, "void", 0};
TYP             stdnullptr = {bt_pointer, 0, 0, 4, {0, 0}, &stdvoidty, "nullptr", 0};

extern TYP     *head;       /* shared with decl */
extern TYP     *istypedef();
extern TYP     *maketype();
extern SYM     *gsearch();
extern SYM     *search();
extern char    *litlate();
extern long     stringlit();
extern long     stringconcat();
extern long     stringlit_n(), stringconcat_n();
extern long     floatlit();
extern TYP     *cplx_binop(), *cplx_cond(), *cplx_neg(), *cplx_conv(), *complex_type();
extern void     cplx_truth();
extern struct enode *cplx_make();
extern long     floatlits();
extern int      dodefined();
extern char    *xalloc();
extern int      oneline;
extern struct slit *strtab;

TYP            *asforcefit();   /* Forward declaration */
TYP            *forcefit();

TYP            *expression();   /* forward declaration */
TYP            *exprnc();   /* forward declaration */
TYP            *unary();    /* forward declaration */
extern struct enode *compound_literal();
extern void     static_ref();

/*
 * Byte stride for pointer arithmetic.  Never trust raw tp->size: during
 * self-host it can be 0, which made cp++ into add.l #0 and hung usage()
 * on ac-self2 -?.
 */
static int
pointer_stride(tp)
    TYP            *tp;
{
    int             s;

    if (tp == NULL)
        return 1;
    s = type_size(tp);
    if (s <= 0)
        return 1;
    return s;
}

struct enode   *
makenode(nt, v1, v2)

/*
 * build an expression node with a node type of nt and values v1 and v2.
 *
 * v1 is a machine word (icon, label, name pointer, or child pointer) stored
 * in the enode union.  Use long, not struct enode *, so 64-bit host builds
 * do not truncate pointers when callers pass integers or char * names.
 */
    enum e_node     nt;
    long            v1;
    struct enode   *v2;
{
    struct enode   *ep;

    ep = (struct enode *) xalloc(SZ_ENODE);
#if defined(AC_HOST_POSIX)
    ep->nodetype = nt;
    ep->size = 0;
    ep->constflag = 0;
    ep->signedflag = 1;
    ep->v.i = v1;
    ep->v.p[1] = v2;
#else
    /*
     * bootstrap/self/Expr.s: words at 0/2/4/6, v.i at 8, v.p[1] at 12.
     * Self-host C members can collapse onto offset 0, so `v.p[1] = v2`
     * wipes nodetype and v1 (NULL for leaves) and putconst prints nothing.
     */
    *(short *) ((char *) ep + 0) = (short) nt;
    *(short *) ((char *) ep + 2) = 0;
    *(short *) ((char *) ep + 4) = 0;
    *(short *) ((char *) ep + 6) = 1;
    *(long *) ((char *) ep + 8) = v1;
    *(struct enode **) ((char *) ep + 12) = v2;
#endif
    return ep;
}

/*
 * Bitfield lvalues: en_ul_ref/en_l_ref with size = 256+width, signedflag = bitpos.
 * (makenode leaves size 0; ordinary refs keep size < 256.)
 */
static int
is_bf_lvalue(ep)
    struct enode   *ep;
{
    if (ep == NULL)
        return 0;
    if (ep->nodetype != en_ul_ref && ep->nodetype != en_l_ref)
        return 0;
    if (ep->size < 256 || ep->size > 256 + 32)
        return 0;
    return 1;
}

static struct enode *
bf_rvalue(ep)
    struct enode   *ep;
{
    int             pos;
    int             wid;
    long            mask;
    struct enode   *e;
    struct enode   *icon;

    pos = (int) ep->signedflag;
    wid = (int) ep->size - 256;
    if (wid >= 32)
        mask = (long) 0xFFFFFFFFUL;
    else
        mask = (1L << wid) - 1L;
    ep->size = 4;
    ep->signedflag = 0;
    e = ep;
    if (pos != 0) {
        icon = makenode(en_icon, (long) pos, NULL);
        icon->constflag = 1;
        e = makenode(en_rsh, e, icon);
        e->signedflag = 0;  /* logical shift before mask */
    }
    icon = makenode(en_icon, mask, NULL);
    icon->constflag = 1;
    e = makenode(en_and, e, icon);
    return e;
}

struct enode *
bf_assign(ep_lv, ep_rv)
    struct enode   *ep_lv;
    struct enode   *ep_rv;
{
    int             pos;
    int             wid;
    long            mask;
    long            clear;
    struct enode   *addr;
    struct enode   *load;
    struct enode   *newv;
    struct enode   *icon;
    struct enode   *store_lv;

    pos = (int) ep_lv->signedflag;
    wid = (int) ep_lv->size - 256;
    if (wid >= 32)
        mask = (long) 0xFFFFFFFFUL;
    else
        mask = (1L << wid) - 1L;
    clear = ~(mask << pos);
    addr = ep_lv->v.p[0];

    icon = makenode(en_icon, mask, NULL);
    icon->constflag = 1;
    newv = makenode(en_and, ep_rv, icon);
    if (pos != 0) {
        icon = makenode(en_icon, (long) pos, NULL);
        icon->constflag = 1;
        newv = makenode(en_lsh, newv, icon);
    }

    load = makenode(en_ul_ref, addr, NULL);
    icon = makenode(en_icon, clear, NULL);
    icon->constflag = 1;
    load = makenode(en_and, load, icon);
    newv = makenode(en_or, load, newv);

    store_lv = makenode(en_ul_ref, addr, NULL);
    return makenode(en_assign, store_lv, newv);
}

int
equal_types(tp1, tp2)
    TYP            *tp1, *tp2;
{
    if (tp1 == tp2)
        return (TRUE);

    if (tp1 != NULL && tp2 != NULL) 
        if (tp1->type == tp2->type) 
            if (equal_types(tp1->btp, tp2->btp)) 
                return (TRUE);
    return (FALSE);
}

static int
is_inttype(tp)
    TYP            *tp;
{
    if (tp == NULL)
        return (FALSE);

    switch (tp->type) {
    case bt_char:
    case bt_uchar:
    case bt_short:
    case bt_ushort:
    case bt_long:
    case bt_unsigned:
    case bt_ulong:
    case bt_ulonglong:
    case bt_longlong:
    case bt_enum:
    case bt_bool:
        return (TRUE);
    default:
        return (FALSE);
    }
}

#define IS_REAL(tp) ((tp)->type == bt_float || (tp)->type == bt_double)

static int
is_pointer(tp)
    TYP            *tp;
{
    return (tp != NULL && tp->type == bt_pointer);
}

/*
 * Looser than equal_types() for argument checking.  Needed for self-host
 * bootstrap: NULL as 0, char* vs void*, enum vs int, and varargs tails.
 */
int
types_compatible(tp1, tp2)
    TYP            *tp1;
    TYP            *tp2;
{
    if (tp1 == NULL || tp2 == NULL)
        return (TRUE);
    if (equal_types(tp1, tp2))
        return (TRUE);
    if (is_inttype(tp1) && is_inttype(tp2))
        return (TRUE);
    /*
     * K&R / AC widen a float parameter to double (declare + en_cfd push).
     * The call still has type float, so float vs double must match or
     * every fp_float_to_long(f) is a prototype mismatch.
     */
    if ((tp1->type == bt_float || tp1->type == bt_double)
        && (tp2->type == bt_float || tp2->type == bt_double))
        return (TRUE);
    if (is_pointer(tp1) && is_pointer(tp2))
        return (TRUE);
    if (is_pointer(tp2) && is_inttype(tp1))
        return (TRUE);
    if (is_pointer(tp1) && tp2->type == bt_void)
        return (TRUE);
    if (is_pointer(tp2) && tp1->type == bt_void)
        return (TRUE);
    /*
     * Function designator vs pointer-to-function (C89 3.2.2.1 / 3.3.2.2).
     * BearSSL passes hs_init/hs_run into br_ssl_engine_hs_reset().
     */
    if ((tp1->type == bt_func || tp1->type == bt_ifunc)
        && is_pointer(tp2) && tp2->btp != NULL
        && (tp2->btp->type == bt_func || tp2->btp->type == bt_ifunc
            || tp2->btp->type == bt_void))
        return (TRUE);
    if ((tp2->type == bt_func || tp2->type == bt_ifunc)
        && is_pointer(tp1) && tp1->btp != NULL
        && (tp1->btp->type == bt_func || tp1->btp->type == bt_ifunc
            || tp1->btp->type == bt_void))
        return (TRUE);
    return (FALSE);
}


static TYP     *ptr_index();
static struct enode *op_assign(), *bf_postinc();
static int      bf_keep = 0;    /* the next unary() is ++ or --'s operand */

TYP            *
deref(node, tp)

/*
 * build the proper dereference operation for a node using the type pointer
 * tp.
 */
    struct enode  **node;
    TYP            *tp;
{
    struct enode   *ep1;

    if (node == NULL || tp == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to deref.\n" );
#endif
        return (NULL);
    }
    if (tp->qualifiers & QUAL_VOLATILE)
        volatile_seen = volatile_fn = 1;

    switch (tp->type) {
    case bt_char:
        *node = makenode(en_b_ref, *node, NULL);
        tp = &stdchar;
        break;
    case bt_bool:
        *node = makenode(en_b_ref, *node, NULL);
        tp = &stdbool;
        break;
    case bt_uchar:
        (*node)->signedflag = 0;
        *node = makenode(en_ub_ref, *node, NULL);
        (*node)->signedflag = 0;
        break;
    case bt_short:
        *node = makenode(en_w_ref, *node, NULL);
        tp = &stdshort;
        break;
    case bt_ushort:
        (*node)->signedflag = 0;
        *node = makenode(en_uw_ref, *node, NULL);
        (*node)->signedflag = 0;
        break;
    /*
     * Enumerations are int-sized (SAS F.3.9 / Decl type_size).  Loading
     * them with en_w_ref used the high 16 bits of a big-endian 4-byte
     * stack slot (always 0 for small values) -- needpunc(semicolon) then
     * always failed and every NDK typedef looked like Punctuation under
     * ac-self.
     */
    case bt_enum:
    case bt_long:
    case bt_pointer:
        *node = makenode(en_l_ref, *node, NULL);
        break;
    case bt_longlong:
        *node = makenode(en_ll_ref, *node, NULL);
        break;
    case bt_unsigned:
        (*node)->signedflag = 0;
        *node = makenode(en_ul_ref, *node, NULL);
        (*node)->signedflag = 0;
        tp = &stdunsigned;
        break;
    case bt_ulonglong:
        (*node)->signedflag = 0;
        *node = makenode(en_ull_ref, *node, NULL);
        (*node)->signedflag = 0;
        tp = &stdulonglong;
        break;
    case bt_struct:
    case bt_union:
        ep1 = makenode(en_icon, (long) type_size(tp), NULL);
        *node = makenode(en_m_ref, *node, ep1);
        break;
    case bt_float:
        *node = makenode(en_f_ref, *node, NULL);
        tp = &stdfloat;
        break;
    case bt_double:
        *node = makenode(en_d_ref, *node, NULL);
        tp = &stddouble;
        break;
    default:
        error(ERR_DEREF, NULL);
        break;
    }
    return tp;
}

TYP            *
nameref(node)

/*
 * nameref will build an expression tree that references an identifier. if
 * the identifier is not in the global or local symbol table then a
 * look-ahead to the next character is done and if it indicates a function
 * call the identifier is coerced to an external function name. non-value
 * references generate an additional level of indirection.
 */
    struct enode  **node;
{
    SYM            *sp;
    SYM            *prefsp;
    TYP            *tp;

    prefsp = NULL;
    sp = gsearch(lastid);

    if (sp == NULL) {
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = maketype ( bt_func, 0 );
        sp->tp->btp = &stdint;
        sp->tp->val_flag = 1;
        sp->name = litlate(lastid);
        sp->storage_class = sc_external;
        sp->value.i = 1;                    /* External is referenced */
        --global_flag;

        getsym();
        /*
         * Declare unknown functions as extern int func()
         */

        if (lastst == openpa) {
            /*
             * C89 implicit "extern int name()": a float or pointer
             * result is then garbage (sqrtf), so say so, as gcc does.
             * Once per name: the symbol is entered here.
             */
            /*
             * Not a pragma's __LIBCALL_/__TAGCALL_ name whose plain
             * name has a prototype (OpenWindowTags under __SASC_60).
             */
            if (warn_implicit && !oneline && strncmp(sp->name, "__LIBCALL_", 10) != 0
                && (call_basename(sp->name) == sp->name
                    || gsearch(call_basename(sp->name)) == NULL)) {
                char            msg[MAX_IDP1 + 40];

                strcpy(msg, "implicit declaration of function '");
                strcat(msg, sp->name);
                strcat(msg, "'");
                warning(ERR_UNDEFINED, msg);
            }
            insert(sp, &gsyms);
            tp = &stdfunc;
            *node = makenode(en_nacon, sp->name, NULL);
            (*node)->constflag = 1;
        }
        else {
            if (oneline) {      /* Preprocessor mode - undefined identifiers are 0 */
                tp = &stdint;
                *node = makenode(en_icon, 0, NULL );
                (*node)->constflag = 1;
            }
            else {
                tp = &stdint;
                ++global_flag;
                sp = (SYM *) xalloc(SZ_SYM);
                sp->tp = tp;
                sp->name = litlate(lastid);
                sp->storage_class = sc_external;
                sp->value.i = 1;                    /* External is referenced */
                --global_flag;
                error(ERR_UNDEFINED, lastid );
                insert(sp, &gsyms);
                *node = makenode(en_nacon, sp->name, NULL);
                (*node)->constflag = 1;
            }
        }
    }
    else {
        if ((tp = sp->tp) == NULL) {
            error(ERR_UNDEFINED, "untyped identifier" );
            return NULL;    /* guard against untyped entries */
        }
        switch (sp->storage_class) {
        case sc_static:
            if (tp->type != bt_func && tp->type != bt_ifunc) 
                *node = makenode(en_labcon, sp->value.i, NULL);
            else {
                *node = makenode(en_nacon, sp->name, NULL);
                static_ref(sp->name);   /* keep its body (Func.c) */
            }
            (*node)->constflag = 1;
            break;
        case sc_external:
            /*
             * __builtin_abs() etc. are usually expanded inline, so they
             * are marked used (XREF of the plain name) only when taken
             * as an address here, or by gen_fcall when it emits a jsr.
             */
            if (call_basename(sp->name) == sp->name)
                sp->value.i = 1;    /* Referenced    */
            else
                prefsp = sp;
            /* FALL-THROUGH */
        case sc_global:
            *node = makenode(en_nacon, sp->name, NULL);
            (*node)->constflag = 1;
            break;
        case sc_const:
            *node = makenode(en_icon, sp->value.i, NULL);
            (*node)->constflag = 1;
            break;
        default:    /* auto and any errors */
            if (sp->storage_class != sc_auto)
                error(ERR_ILLCLASS, NULL);
            *node = makenode(en_autocon, icon_unpoison(sp->value.i), NULL);
            break;
        }
        if (tp->val_flag == 0)
            tp = deref(node, tp);
        getsym();
        if (prefsp != NULL && lastst != openpa)
            prefsp->value.i = 1;
    }
    return tp;
}

extern void     widen_ll();
int             isscalar();

static int
is_ll_type(tp)
    TYP            *tp;
{
    return tp != NULL
        && (tp->type == bt_longlong || tp->type == bt_ulonglong);
}

/*
 * Calls through a function pointer: codegen has no symbol to look the
 * callee type up by (named calls use gsearch), so record it here.  The
 * en_info node's v.p[1] hint chain has one node per argument, or is NULL
 * (Init.c auto_call3), and only call_noted_type() reads it; a mark node
 * after the last hint carries the function type.  The mark is a leaf
 * (en_icon holding the TYP pointer): passes that walk the whole tree
 * (inlining's copy, the optimizer) must not take the type for a child.
 */
void
call_note_type(info, ftp)
    struct enode   *info;
    TYP            *ftp;
{
    struct enode   *mark, *hint;

    if (info == NULL || info->nodetype != en_info || ftp == NULL)
        return;
    mark = makenode(en_icon, NULL, NULL);
    mark->v.i = (long) ftp;
    hint = info->v.p[1];
    if (hint == NULL) {
        info->v.p[1] = mark;
        return;
    }
    while (hint->v.p[1] != NULL)
        hint = hint->v.p[1];
    hint->v.p[1] = mark;
}

/* The type call_note_type() recorded, or NULL. */
TYP            *
call_noted_type(info)
    struct enode   *info;
{
    struct enode   *arg, *hint;

    if (info == NULL || info->nodetype != en_info)
        return NULL;
    arg = info->v.p[0];
    hint = info->v.p[1];
    while (arg != NULL && hint != NULL) {
        arg = arg->v.p[1];
        hint = hint->v.p[1];
    }
    if (arg != NULL || hint == NULL || hint->nodetype != en_icon)
        return NULL;
    return (TYP *) hint->v.i;
}

struct enode   *
parmlist(ftp)
    TYP            *ftp;            /* the function's type, or NULL */

/*
 * parmlist will build a list of parameter expressions in a function call and
 * return a pointer to the last expression parsed. since parameters are
 * generally pushed from right to left we get just what we asked for...
 */
{
    int             parmsize;
    struct enode   *ep1, *ep2, *ep3;
    enum e_node     etp;
    TYP            *tp1, *tp2;
    SYM            *sp1;

    ep1 = ep2 = ep3 = NULL;
    sp1 = NULL;
    tp1 = tp2 = NULL;

    parmsize = 0;

    /*
     * An old-style (K&R) definition is not a prototype (C89 6.3.2.2):
     * arguments get the default promotions only, never a type check.
     */
    if (ftp != NULL && !ftp->kr_func)
        sp1 = ftp->lst.head;

    while (lastst != closepa) {
        tp1 = exprnc(&ep2); /* evaluate a parameter                         */

        /* Prototype description; none past the last named parameter. */
        tp2 = (sp1 != NULL) ? sp1->tp : NULL;

        if (tp1 != NULL) {
            /* Apply array decay for function parameters */
            tp1 = array_decay(tp1, &ep2);
            
            /*
             * A prototype converts the argument to the parameter type
             * (C89 6.3.2.2).  64-bit parameters need it most: an int
             * argument pushed 4 bytes where the callee reads 8.
             */
            if (tp2 != NULL && is_ll_type(tp2) && !is_ll_type(tp1)
                && (is_inttype(tp1) || tp1->type == bt_pointer)) {
                widen_ll(&ep2, tp1);
                tp1 = tp2;
            }
            else if (tp2 != NULL && is_ll_type(tp1) && !is_ll_type(tp2)
                     && tp2->type != bt_bool
                     && (is_inttype(tp2) || tp2->type == bt_pointer)) {
                ep2 = makenode(en_llcl, ep2, NULL);
                tp1 = tp2;
            }
            /*
             * Integer to floating parameter or back (h(3) for double h(double)):
             * convert as a cast would, or an int is pushed 4 bytes where the
             * callee reads 8.  The float/double paths below push the result.
             */
            else if (tp2 != NULL && tp2->type == bt_bool
                     && tp1->type != bt_bool && !IS_CPLX(tp1)
                     && tp1->type != bt_struct && tp1->type != bt_union) {
                tp1 = asforcefit(NULL, tp2, &ep2, tp1);
            }
            /* complex parameter, or complex argument to a real one */
            else if (tp2 != NULL && (IS_CPLX(tp1) || IS_CPLX(tp2))
                     && !(IS_CPLX(tp1) && IS_CPLX(tp2)
                          && tp1->cplx == tp2->cplx)) {
                tp1 = asforcefit(NULL, tp2, &ep2, tp1);
            }
            else if (tp2 != NULL
                     && ((IS_REAL(tp2) && is_inttype(tp1))
                         || (IS_REAL(tp1) && is_inttype(tp2)))) {
                tp1 = asforcefit(NULL, tp2, &ep2, tp1);
            }
            if (tp2 != NULL) {
                if (!types_compatible(tp1, tp2))
                    error(ERR_PROTO, NULL);
            }
/* TODO
If assigning prototypes based on prior usage, duplicate this type and assign 
it to sp1->tp.
*/
            /*
             * Float args must be widened to double (K&R / cclib).  Only
             * en_f_ref used to get en_cfd; float ops (f++, f+g, ...) kept
             * size 4 while the callee reads 8 - IEEE float bits in the
             * high word of a double decode as 2^15 / 2^17 (32768 / 131072).
             */
            if (tp1->type == bt_struct || tp1->type == bt_union) {
                /*
                 * Passed by value: a struct expression is its address,
                 * so mark it en_m_ref for push_param to copy the bytes
                 * (it pushed the address; the callee reads the copy).
                 */
                int             n;

                n = type_size(tp1);
                if (ep2->nodetype != en_m_ref)
                    ep2 = makenode(en_m_ref, ep2,
                                   makenode(en_icon, (long) n, NULL));
                parmsize += (n <= 2) ? 4 : ((n + 3) & ~3);
            } else if (tp1->type == bt_float) {
                ep2 = makenode(en_cfd, ep2, NULL);
                parmsize += 8;
            } else if (tp1->type == bt_double) {
                parmsize += 8;
            } else {
                switch (ep2->nodetype) {
                case en_b_ref:
                    ep2 = makenode(en_cbl, ep2, NULL);
                    parmsize += 4;
                    break;
                case en_ub_ref:
                    ep2 = makenode(en_cbl, ep2, NULL);
                    ep2->signedflag = 0;
                    parmsize += 4;
                    break;
                case en_w_ref:
                    ep2 = makenode(en_cwl, ep2, NULL);
                    parmsize += 4;
                    break;
                case en_uw_ref:
                    ep2 = makenode(en_cwl, ep2, NULL);
                    ep2->signedflag = 0;
                    parmsize += 4;
                    break;
                default:
                    parmsize += is_ll_type(tp1) ? 8 : 4;
                    break;
                }
            }
        }
        ep1 = makenode(en_void, ep2, ep1);
        if (ep2)
            etp = ep2->nodetype;
        else
            etp = en_void;
        ep3 = makenode(etp, NULL, ep3);

        if (lastst != comma)
            break;

        getsym();

        if (sp1 != NULL)/* Advance to the next prototype variable */
            sp1 = sp1->next;
    }
    ep1 = makenode(en_info, ep1, ep3);

    if (parmsize > maxparmsize)
        maxparmsize = parmsize;

    return ep1;
}

/*
 * SAS/C resolves the library base named in a #pragma libcall as an
 * ordinary identifier, so a local or parameter of that name is used in
 * place of the global (struct Library *SocketBase = conn->base; recv(..)
 * in code that serves several tasks).  Pass the local's value as a hidden
 * argument pushed before the others, and mark the call for Builtins.c
 * lvo_emit, which loads A6 from that slot.
 */
extern char    *pragma_base_of();

static void
call_local_pragma_base(call)
    struct enode   *call;
{
    char           *bname;
    SYM            *bsp;
    struct enode   *info;
    struct enode   *bnode;

    if (call == NULL || call->v.p[0] == NULL
        || call->v.p[0]->nodetype != en_nacon)
        return;
    info = call->v.p[1];
    if (info == NULL || info->nodetype != en_info)
        return;
    bname = pragma_base_of(call->v.p[0]->v.sp);
    if (bname == NULL)
        return;
    bsp = gsearch(bname);
    if (bsp == NULL || bsp->storage_class != sc_auto || bsp->tp == NULL
        || bsp->tp->type != bt_pointer || bsp->tp->val_flag != 0)
        return;
    bnode = makenode(en_autocon, icon_unpoison(bsp->value.i), NULL);
    (void) deref(&bnode, bsp->tp);
    info->v.p[0] = makenode(en_void, (long) bnode, info->v.p[0]);
    info->v.p[1] = makenode(bnode->nodetype, NULL, info->v.p[1]);
    info->constflag = 2;
}

int
castbegin(st)

/*
 * return 1 if st in set of [ kw_char, kw_short, kw_long, kw_int, kw_float,
 * kw_double, kw_struct, kw_union, kw_enum ]
 */
    int             st; /* enum e_sym -- int width for ac-self params */
{
    TYP            *tp;

    tp = istypedef(NULL);

    return (tp != NULL) ||
        st == kw_char || st == kw_short || st == kw_int ||
        st == kw_long || st == kw_float || st == kw_double ||
        st == kw_complex ||
        st == kw_enum || st == kw_struct || st == kw_union ||
        st == kw_void || st == kw_unsigned || st == kw_signed ||
        st == kw_bool || st == kw_int8 || st == kw_uint8 ||
        st == kw_int16 || st == kw_uint16 || st == kw_int32 ||
        st == kw_uint32 || st == kw_int64 || st == kw_uint64 ||
        st == kw_intptr || st == kw_uintptr ||
        st == kw_intmax || st == kw_uintmax ||
        st == kw_off_t || st == kw_ssize_t ||
        st == kw_mode_t || st == kw_time_t ||
        st == kw_size_t || st == kw_typeof ||
        st == kw_const || st == kw_volatile ||
        st == kw_restrict || st == kw_inline || st == kw_noreturn ||
        st == kw_register || st == kw_asm;
}

/*
 * The member of tp called name, looking through anonymous structs and
 * unions (C11 6.7.2.1).  *off is the offset of the one it was found in.
 */
SYM            *
member_find(name, tp, off)
    char           *name;
    TYP            *tp;
    long           *off;
{
    SYM            *sp, *ap;
    long            o;

    *off = 0;
    sp = search(name, tp->lst.head);
    if (sp != NULL)
        return sp;
    for (ap = tp->lst.head; ap != NULL; ap = ap->next) {
        if (ap->name == NULL || ap->name[0] != '\0' || ap->tp == NULL)
            continue;
        sp = member_find(name, ap->tp, &o);
        if (sp != NULL) {
            *off = (long) ap->value.i + o;
            return sp;
        }
    }
    return NULL;
}

/*
 * <complex.h> builtins: __builtin_complex(re, im) (CMPLX, _Complex_I) is
 * a double _Complex; __builtin_creal(z) / __builtin_cimag(z) a double.
 */
static TYP     *
cplx_builtin(node)
    struct enode  **node;
{
    struct enode   *ep1, *ep2, *a[1];
    TYP            *tp1, *tp2;
    int             which;
    extern struct enode *cplx_part();

    which = lastid[11];         /* 'o'mplex, 'r'eal, 'i'mag */
    getsym();
    needpunc(openpa);
    tp1 = exprnc(&ep1);
    if (which == 'o') {
        needpunc(comma);
        tp2 = exprnc(&ep2);
        needpunc(closepa);
        if (tp1 == NULL || tp2 == NULL || IS_CPLX(tp1) || IS_CPLX(tp2)) {
            error(ERR_MISMATCH, NULL);
            return NULL;
        }
        *node = cplx_make(ep1, tp1, ep2, tp2);
        return complex_type(2);
    }
    needpunc(closepa);
    if (tp1 == NULL)
        return NULL;
    (void) a;
    *node = cplx_part(ep1, tp1, which == 'i');
    return &stddouble;
}

static TYP     *postfix();

TYP            *
primary(node)

/*
 * primary will parse a primary expression and set the node pointer returning
 * the type of the expression parsed. primary expressions are any of: id
 * constant string ( expression ) primary[ expression ] primary.id
 * primary->id primary( parameter list )
 */
    struct enode  **node;
{
    int             index;
    struct enode   *pnode;
    TYP            *tptr, *tp;
    int             to_void;

    pnode = NULL;
    switch (lastst) {
    case id:
        if (strncmp(lastid, "__builtin_c", 11) == 0
            && (strcmp(lastid, "__builtin_complex") == 0
                || strcmp(lastid, "__builtin_creal") == 0
                || strcmp(lastid, "__builtin_cimag") == 0)) {
            tptr = cplx_builtin(&pnode);
            break;
        }
        tptr = nameref(&pnode);
        break;
    case iconst:
        tptr = ival_unsigned ? &stdunsigned : &stdint;
        pnode = makenode(en_icon, (long) ival, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case lconst:
        /* long and unsigned long are both 4 bytes on Amiga */
        tptr = ival_unsigned ? &stdunsigned : &stdint;
        pnode = makenode(en_icon, (long) ival, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case llconst:
        /*
         * 64-bit constant: low in v.i, high in a child en_icon at v.p[1].
         * Memory / ABI layout is m68k big-endian (hi then lo).
         */
        tptr = ival_unsigned ? &stdulonglong : &stdlonglong;
        pnode = makenode(en_icon, (long) ival,
                         makenode(en_icon, (long) ival_hi, NULL));
        pnode->size = 8;
        pnode->constflag = 1;
        pnode->signedflag = !ival_unsigned;
        if (pnode->v.p[1] != NULL)
            pnode->v.p[1]->constflag = 1;
        getsym();
        break;
    case cconst:
        tptr = &stdint;
        pnode = makenode(en_icon, (long) ival, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case kw_true:
        tptr = &stdbool;
        pnode = makenode(en_icon, 1L, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case kw_false:
        tptr = &stdbool;
        pnode = makenode(en_icon, 0L, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case kw_nullptr:
        tptr = &stdnullptr;
        pnode = makenode(en_icon, 0L, NULL);
        pnode->constflag = 1;
        getsym();
        break;
    case sconst:
        /*
         * C89: a string literal has type char[N] (N includes NUL), not
         * char *.  Decay to pointer happens by using the address value
         * with a pointer-compatible type in assignments; sizeof must
         * see the array size (stdstring's size of 4 was wrong for all
         * lengths).
         */
        {
            struct slit    *lp;
            int             len;

            index = (int) stringlit_n(laststr, laststr_len);
            pnode = makenode(en_labcon, (long) index, NULL);
            pnode->constflag = 1;
            getsym();
            while (lastst == sconst) {
                stringconcat_n(index, laststr, laststr_len);
                getsym();
            }
            len = 1;
            for (lp = strtab; lp != NULL; lp = lp->next) {
                if (lp->label == (long) index) {
                    len = (int) lp->len + 1;
                    break;
                }
            }
            tptr = maketype(bt_pointer, len);
            tptr->val_flag = 1;
            tptr->btp = &stdchar;
        }
        break;
    case rconst:
        /*
         * f/F -> IEEE single in the literal pool (floatlits, integer d->s).
         * Runtime en_cdf/.Fd2s on every float suffix still crashes under
         * soft-float; keep en_cdf only for real double->float casts.
         * Plain / l/L -> double pool (long double == double on Amiga).
         */
        if (rval_float_suffix == 1) {
            tptr = &stdfloat;
            pnode = makenode(en_labcon, floatlits(rval), NULL);
        }
        else {
            tptr = &stddouble;
            pnode = makenode(en_labcon, floatlit(rval), NULL);
        }
        tptr = deref(&pnode, tptr);
        getsym();
        break;
    case openpa:
        getsym();
        if (!castbegin(lastst)) {
            /*
             * In #if/#elif (oneline), use exprnc so a ')' stops the
             * subexpression before || / && outside the parens.
             */
            if (oneline)
                tptr = exprnc(&pnode);
            else
                tptr = expression(&pnode);
            needpunc(closepa);
        }
        else {      /* cast operator */
            /* (void) with no declarator: void is a long inside AC */
            to_void = lastst == kw_void;
            decl(NULL); /* do cast declaration */
            decl1();
            tptr = head;
            if (tptr == NULL || tptr->type != bt_long)
                to_void = 0;
            needpunc(closepa);
            if (lastst == begin) {
                /* C99 compound literal (T){ ... }: a postfix-expression */
                pnode = compound_literal(&tptr);
                if (pnode == NULL)
                    tptr = NULL;
                break;
            }
            if ((tp = unary(&pnode)) != NULL) {
                /* C89 6.3.4: any expression may be cast to void */
                if (to_void
                    && (tp->type == bt_struct || tp->type == bt_union))
                    ;
                else
                    tptr = asforcefit(NULL, tptr, &pnode, tp);
            }
            else {
                error(ERR_IDEXPECT, NULL);
                tptr = NULL;
            }
        }
        break;
    default:
        return NULL;
    }

    if (tptr == NULL) {
        return (NULL);
    }
    return postfix(node, pnode, tptr);
}

/*
 * #pragma libcall / flibcall makes a function name a macro for
 * __LIBCALL_name / __FLIBCALL_name, which nameref() enters as an implicit
 * int function.  When the prototype came before the pragma (as in the
 * NDK's proto/ headers), copy its parameters and result type: with the
 * int result FindTask(0)->tc_Node had no pointer to follow, and double
 * and 64-bit results were converted from an int.
 * Only these are copied: the pragma, not the prototype, says how the
 * arguments are passed.  Returns the type to call name with; tp when it
 * is no pragma name or has no prototype.
 */
static TYP     *
pragma_call_type(name, tp)
    char           *name;
    TYP            *tp;
{
    SYM            *sp, *psp;

    if (strncmp(name, "__LIBCALL_", 10) != 0
        && strncmp(name, "__FLIBCALL_", 11) != 0
        && strncmp(name, "__TAGCALL_", 10) != 0)
        return tp;
    sp = gsearch(name);
    psp = gsearch(call_basename(name));
    if (sp == NULL || sp->tp == NULL || psp == NULL || psp->tp == NULL
        || (psp->tp->type != bt_func && psp->tp->type != bt_ifunc))
        return tp;
    if (psp->tp->lst.head != NULL)
        sp->tp->lst = psp->tp->lst;
    if (psp->tp->btp != NULL)
        sp->tp->btp = psp->tp->btp;
    return sp->tp;
}

/* the [], ., -> and () operators that follow the operand pnode */
static TYP     *
postfix(node, pnode, tptr)
    struct enode  **node, *pnode;
    TYP            *tptr;
{
    struct enode   *qnode, *rnode;
    SYM            *sp;
    TYP            *tp, *tp2, *ctp;
    long            moff;

    for (;;) {
        switch (lastst) {
        case openbr:    /* build a subscript reference */
            getsym();
            tp = expression(&rnode);

            if (tptr->type != bt_pointer) {
                if (tp->type != bt_pointer) {
                    error(ERR_NOPOINTER, NULL);
                    break;
                }
                qnode = pnode;
                pnode = rnode;
                rnode = qnode;

                tp2 = tptr;
                tptr = tp;
                tp = tp2;
            }

            tptr = tptr->btp;

            if (rnode == NULL) {
                error(ERR_SYNTAX, NULL);
                break;
            }

            tp = ptr_index(&rnode, tp);

            {
                int             esz;

                /*
                 * Size 0: incomplete array, index is already a byte offset.
                 * Size 1: char/uchar, i*1 must not go through .lmuls
                 * (bd_checksum data[i] did jsr per byte).
                 */
                esz = type_size(tptr);
                if (esz <= 1)
                    qnode = rnode;
                else {
                    qnode = makenode(en_icon, (long) esz, NULL);
                    qnode->constflag = 1;
                    qnode = makenode(en_mul, qnode, rnode);
                    qnode->constflag = rnode->constflag &&
                        qnode->v.p[0]->constflag;
                }
            }
            pnode = makenode(en_add, pnode, qnode);
            pnode->constflag = qnode->constflag && pnode->v.p[1]->constflag;
            if (tptr->val_flag == 0)
                tptr = deref(&pnode, tptr);
            needpunc(closebr);
            break;
        case pointsto:
            if (tptr->type != bt_pointer)
                error(ERR_NOPOINTER, NULL);
            else
                tptr = tptr->btp;
            if (tptr->val_flag == 0)
                pnode = makenode(en_l_ref, pnode, NULL);

            /*
             * fall through to dot operation
             */
        case dot:
            getsym();   /* past -> or . */
            if (tptr != NULL && (tptr->qualifiers & QUAL_VOLATILE))
                volatile_seen = volatile_fn = 1;
            if (tptr != NULL && tptr->type == bt_union && tptr->size >= 4)
                union_seen = 1;
            if (lastst != id)
                error(ERR_IDEXPECT, NULL);
            else {
                sp = member_find(lastid, tptr, &moff);
                if (sp == NULL)
                    error(ERR_NOMEMBER, NULL);
                else {
                    tptr = sp->tp;
                    if (SYM_IS_BF(sp->value.i)) {
                        /*
                         * Bitfield: address of storage unit, marked lvalue
                         * (size=256+width, signedflag=bitpos) for assign/RMW.
                         */
                        qnode = makenode(en_icon,
                            moff + (long) SYM_BF_BYTE(sp->value.i), NULL);
                        qnode->constflag = 1;
                        pnode = makenode(en_add, pnode, qnode);
                        pnode->constflag = pnode->v.p[0]->constflag;
                        pnode = makenode(en_ul_ref, pnode, NULL);
                        pnode->size = 256 + SYM_BF_WID(sp->value.i);
                        pnode->signedflag = (short) SYM_BF_POS(sp->value.i);
                    } else {
                        qnode = makenode(en_icon,
                            moff + icon_unpoison(sp->value.i), NULL);
                        qnode->constflag = 1;
                        pnode = makenode(en_add, pnode, qnode);
                        pnode->constflag = pnode->v.p[0]->constflag;
                        if (tptr->val_flag == 0)
                            tptr = deref(&pnode, tptr);
                    }
                }
                getsym();   /* past id */
            }
            break;
        case openpa:    /* function reference */
            getsym();
            /*
             * C89: fp(args) is valid when fp has type pointer-to-function
             * (same as (*fp)(args)).  nameref already loaded the pointer
             * value for auto/global fp; only peel the type here.
             * ctp keeps the pointer: int (* __regargs fp)() marks it.
             */
            if (pnode->nodetype == en_nacon)
                tptr = pragma_call_type(pnode->v.sp, tptr);
            ctp = tptr;
            if (tptr->type == bt_pointer && tptr->btp != NULL
                && (tptr->btp->type == bt_func
                    || tptr->btp->type == bt_ifunc))
                tptr = tptr->btp;
            if (tptr->type != bt_func && tptr->type != bt_ifunc)
                error(ERR_NOFUNC, NULL);
            else
                tptr = tptr->btp;

            if (pnode->nodetype != en_nacon)
                sp = NULL;
            else
                sp = gsearch(pnode->v.sp);

            /* a call through a pointer converts by the pointer's type */
            if (sp != NULL)
                tp2 = sp->tp;
            else
                tp2 = ctp->type == bt_pointer ? ctp->btp : ctp;
            pnode = makenode(en_fcall, pnode, parmlist(tp2));
            if (pnode->v.p[0]->nodetype != en_nacon)
                call_note_type(pnode->v.p[1], ctp);
            else
                call_local_pragma_base(pnode);
            pnode->size = type_size(tptr);
            if (IS_CPLX(tptr))
                pnode->signedflag = FC_CPLX;    /* returned in registers */
            else if (IS_SRET(tptr))
                pnode->signedflag = FC_SRET;    /* hidden result pointer */
            else if (tptr != NULL && tptr->type == bt_float)
                pnode->signedflag = FC_FLT;
            needpunc(closepa);
            break;
        default:
            goto fini;
        }
    }
fini:
    *node = pnode;
    return tptr;
}

int
lvalue(node)

/*
 * this function returns true if the node passed is an lvalue. this can be
 * qualified by the fact that an lvalue must have one of the dereference
 * operators as it's top node.
 */
    struct enode   *node;
{
    switch (node->nodetype) {
    case en_b_ref:
    case en_ub_ref:
    case en_w_ref:
    case en_uw_ref:
    case en_l_ref:
    case en_ul_ref:
    case en_ll_ref:
    case en_ull_ref:
    case en_m_ref:
    case en_f_ref:
    case en_d_ref:
        return TRUE;
    case en_cbl:
    case en_cwl:
    case en_cbw:
    case en_clf:
    case en_cld:
    case en_cfl:
    case en_cdl:
    case en_cfd:
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
        return lvalue(node->v.p[0]);
    }
    return FALSE;
}

/*
 * Integer promotion of the operand of unary - and ~: char, short and
 * _Bool become int (C89 3.3.3.3).  -(unsigned char)b is negative; with
 * the operand's type kept, storing it into a long zero-extended a byte.
 */
static TYP     *
unary_promote(tp)
    TYP            *tp;
{
    if (tp != NULL && (tp->type == bt_char || tp->type == bt_uchar
        || tp->type == bt_short || tp->type == bt_ushort
        || tp->type == bt_bool))
        return &stdint;
    return tp;
}

TYP            *
unary(node)

/*
 * unary evaluates unary expressions and returns the type of the expression
 * evaluated. unary expressions are any of:
 * 
 * primary primary++ primary-- !unary ~unary ++unary --unary +unary -unary *unary
 * &unary (typecast)unary sizeof(typecast)
 * 
 */
    struct enode  **node;
{
    TYP            *tp, *tp1;
    struct enode   *ep1, *ep2, *ep3;
    int             flag, seen, keep;
    long            i;

    keep = bf_keep;
    bf_keep = 0;
    flag = 0;
    ep1 = NULL;
    ep2 = NULL;
    ep3 = NULL;
    tp = NULL;
    switch (lastst) {
    case autodec:
        flag = 1;
        /* fall through to common increment */
    case autoinc:
        getsym();
        bf_keep = 1;
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        if (! lvalue(ep1) || IS_CPLX(tp))
            error(ERR_LVALUE, NULL);
        else if (is_bf_lvalue(ep1) || tp->type == bt_float
                 || tp->type == bt_double || tp->type == bt_bool)
            ep1 = op_assign(flag ? '-' : '+', ep1, tp,
                           makenode(en_icon, 1L, NULL), &stdint);
        else {
            if (tp->type == bt_pointer)
                ep2 = makenode(en_icon, (long) pointer_stride(tp->btp), NULL);
            else
                ep2 = makenode(en_icon, 1L, NULL);
            ep2->constflag = 1;

            ep1 = makenode(flag ? en_assub : en_asadd, ep1, ep2);
        }
        break;
    case plus:
        /* C89 unary + : value of the operand (after integer promotions). */
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        break;
    case minus:
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        if (IS_CPLX(tp)) {
            tp = cplx_neg(&ep1, tp);
            break;
        }
        switch (tp->type) {
        case bt_float:
            ep1 = makenode(en_fnegs, ep1, NULL);
            break;
        case bt_double:
            ep1 = makenode(en_fnegd, ep1, NULL);
            break;
        default:
            ep1 = makenode(en_uminus, ep1, NULL);
            tp = unary_promote(tp);
            break;
        }
        ep1->constflag = ep1->v.p[0]->constflag;
        break;
    case sym_not:
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        if (IS_CPLX(tp))
            cplx_truth(&ep1, tp);
        ep1 = makenode(en_not, ep1, NULL);
        ep1->constflag = ep1->v.p[0]->constflag;
        tp = &stdint;           /* !x is int whatever x is (C89 3.3.3.3) */
        break;
    case sym_compl:
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        ep1 = makenode(en_compl, ep1, NULL);
        ep1->constflag = ep1->v.p[0]->constflag;
        tp = unary_promote(tp);
        break;
    case star:
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        if (tp->btp == NULL)
            error(ERR_DEREF, NULL);
        else
            tp = tp->btp;
        if (tp->val_flag == 0)
            tp = deref(&ep1, tp);
        break;
    case sym_and:
        getsym();
        tp = unary(&ep1);
        if (tp == NULL) {
            error(ERR_IDEXPECT, NULL);
            return NULL;
        }
        /*
         * A struct/union/array/function expression (val_flag) already
         * denotes its address: '*p' of such a type leaves the load of p
         * (unary star does not deref it), so &*p must keep that load --
         * stripping it gave &p (Mbed TLS ecp.c MOD_MUL: ecp_modp(&(*X))).
         * Only an explicit en_m_ref copy node is an address wrapper.
         */
        if (lvalue(ep1) && (tp->val_flag == 0 || ep1->nodetype == en_m_ref))
            ep1 = ep1->v.p[0];
        else if (ep1->nodetype == en_void && tp->val_flag == 0) {
            /* &(int){ x }: a scalar compound literal is (init, object) */
            ep2 = ep1;
            while (ep2->v.p[1] != NULL && ep2->v.p[1]->nodetype == en_void)
                ep2 = ep2->v.p[1];
            if (ep2->v.p[1] != NULL && lvalue(ep2->v.p[1]))
                ep2->v.p[1] = ep2->v.p[1]->v.p[0];
        }
        tp1 = (TYP *) xalloc(SZ_TYP);
        tp1->size = 4;
        tp1->type = bt_pointer;
        tp1->btp = tp;
        tp1->val_flag = 0;
        tp1->lst.head = NULL;
        tp1->sname = NULL;
        tp = tp1;
        break;
    case kw_defined:
        /*
         * dodefined() consumes the operand via getch/getid.  One getsym()
         * leaves lastst on the following token for the caller.
         */
        ep1 = makenode(en_icon, (long) dodefined(), NULL);
        ep1->constflag = 1;
        tp = &stdint;
        getsym();
        break;
    case kw_sizeof:
        getsym();
        if (lastst == openpa) {
            getsym();
            if (castbegin(lastst)) {
                /*
                 * sizeof ( type-name )
                 */
                decl(NULL);
                decl1();
                if (head != NULL)
                    ep1 = makenode(en_icon, (long) type_size(head), NULL);
                else {
                    error(ERR_IDEXPECT, NULL);
                    ep1 = makenode(en_icon, 1L, NULL);
                }
                needpunc(closepa);
            }
            else {
                /*
                 * Not a type: '(' begins a unary-expression (e.g. BearSSL
                 * sizeof ENG->pad with ENG expanding to ((type *)...)).
                 * Push the peeked token back, restore openpa, parse unary.
                 */
                ungetsym();
                lastst = openpa;
                tp1 = unary(&ep2);
                if (tp1 != NULL)
                    ep1 = makenode(en_icon, (long) type_size(tp1), NULL);
                else {
                    error(ERR_IDEXPECT, NULL);
                    ep1 = makenode(en_icon, 1L, NULL);
                }
            }
        }
        else {
            tp1 = unary(&ep2);
            if (tp1 != NULL)
                ep1 = makenode(en_icon, (long) type_size(tp1), NULL);
            else {
                error(ERR_IDEXPECT, NULL);
                ep1 = makenode(en_icon, 1L, NULL);
            }
        }
        ep1->constflag = 1;
        tp = &stdint;
        break;
    case kw_alignof:
        /*
         * C11/C23: _Alignof(type) / alignof(type).  Parentheses are required
         * by the standard; we also accept the sizeof-like optional form.
         */
        getsym();
        if (seen = (lastst == openpa))
            needpunc(openpa);
        if (castbegin(lastst)) {
            decl(NULL);
            decl1();
            if (head != NULL)
                ep1 = makenode(en_icon, (long) alignment(head), NULL);
            else {
                error(ERR_IDEXPECT, NULL);
                ep1 = makenode(en_icon, 1L, NULL);
            }
        }
        else {
            head = exprnc(&ep2);
            if (head != NULL)
                ep1 = makenode(en_icon, (long) alignment(head), NULL);
            else {
                error(ERR_IDEXPECT, NULL);
                ep1 = makenode(en_icon, 1L, NULL);
            }
        }
        ep1->constflag = 1;
        tp = &stdint;
        if (seen)
            needpunc(closepa);
        break;

    default:
        tp = primary(&ep1);
        if (tp == NULL) {
            *node = ep1;
            return NULL;
        }
        if (tp->type == bt_pointer)
            i = pointer_stride(tp->btp);
        else
            i = 1;
        if (lastst == autoinc || lastst == autodec) {
            flag = (lastst == autodec);
            ep2 = makenode(en_icon, (long) i, NULL);
            ep2->constflag = 1;
            if (!lvalue(ep1) || IS_CPLX(tp))
                error(ERR_LVALUE, NULL);
            else if (is_bf_lvalue(ep1))
                ep1 = bf_postinc(ep1, tp, flag);
            else if (tp->type == bt_float || tp->type == bt_double) {
                ep2 = makenode(tp->type == bt_float ? en_clf : en_cld,
                               flag ? makenode(en_uminus, ep2, NULL) : ep2,
                               NULL);
                ep1 = makenode(tp->type == bt_float ? en_faincs : en_faincd,
                               ep1, ep2);
            }
            else
                ep1 = makenode(flag ? en_adec : en_ainc, ep1, ep2);
            getsym();
            if (lastst == openbr || lastst == pointsto)     /* p++[-1] */
                tp = postfix(&ep1, ep1, tp);
        }
        break;
    }
    /*
     * Bitfield members stay as marked lvalues only for assignment targets
     * (asnop looks at lastst after unary returns).  All other uses extract.
     */
    if (is_bf_lvalue(ep1) && !keep
        && lastst != assign
        && lastst != asplus && lastst != asminus
        && lastst != astimes && lastst != asdivide
        && lastst != asmodop
        && lastst != aslshift && lastst != asrshift
        && lastst != asand && lastst != asor && lastst != aseor)
        ep1 = bf_rvalue(ep1);
    *node = ep1;
    return tp;
}

int
isscalar(tp)

/*
 * this function returns true when the type of the argument is one of char,
 * short, unsigned, or long.
 */
    TYP            *tp;
{
    return
        (tp->type == bt_char || tp->type == bt_uchar ||
         tp->type == bt_short || tp->type == bt_ushort ||
         tp->type == bt_long || tp->type == bt_longlong ||
         tp->type == bt_unsigned || tp->type == bt_ulonglong ||
         tp->type == bt_bool);
}

TYP            *
multops(node)

/*
 * multops parses the multiply priority operators. the syntax of this group
 * is:
 * 
 * unary multop * unary multop / unary multop % unary
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2;
    TYP            *tp1, *tp2;
    enum e_sym      oper;

    tp1 = unary(&ep1);
    if (tp1 == NULL)
        return NULL;
    while (lastst == star || lastst == divide || lastst == modop) {
        oper = lastst;
        getsym();   /* move on to next unary op */
        tp2 = unary(&ep2);
        if (tp2 == NULL) {
            error(ERR_IDEXPECT, NULL);
            *node = ep1;
            return tp1;
        }
        if (IS_CPLX(tp1) || IS_CPLX(tp2)) {
            tp1 = cplx_binop(oper == star ? '*' : oper == divide ? '/' : '%',
                             &ep1, tp1, &ep2, tp2);
            continue;
        }
        tp1 = forcefit(&ep1, tp1, &ep2, tp2);
        switch (oper) {
        case star:
            switch (tp1->type) {
            case bt_float:
                ep1 = makenode(en_fmuls, ep1, ep2);
                break;
            case bt_double:
                ep1 = makenode(en_fmuld, ep1, ep2);
                break;
            case bt_ulonglong:
                ep1 = makenode(en_ullmul, ep1, ep2);
                ep1->signedflag = 0;
                break;
            case bt_longlong:
                ep1 = makenode(en_llmul, ep1, ep2);
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
                ep1 = makenode(en_umul, ep1, ep2);
                ep1->signedflag = 0;
                break;
            default:
                ep1 = makenode(en_mul, ep1, ep2);
                break;
            }
            break;
        case divide:
            switch (tp1->type) {
            case bt_float:
                ep1 = makenode(en_fdivs, ep1, ep2);
                break;
            case bt_double:
                ep1 = makenode(en_fdivd, ep1, ep2);
                break;
            case bt_ulonglong:
                ep1 = makenode(en_ulldiv, ep1, ep2);
                ep1->signedflag = 0;
                break;
            case bt_longlong:
                ep1 = makenode(en_lldiv, ep1, ep2);
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
                ep1 = makenode(en_udiv, ep1, ep2);
                ep1->signedflag = 0;
                break;
            default:
                ep1 = makenode(en_div, ep1, ep2);
                break;
            }
            break;
        case modop:
            switch (tp1->type) {
            case bt_float:
                ep1 = makenode(en_fmods, ep1, ep2);
                break;
            case bt_double:
                ep1 = makenode(en_fmodd, ep1, ep2);
                break;
            case bt_ulonglong:
                ep1 = makenode(en_ullmod, ep1, ep2);
                ep1->signedflag = 0;
                break;
            case bt_longlong:
                ep1 = makenode(en_llmod, ep1, ep2);
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
                ep1 = makenode(en_umod, ep1, ep2);
                ep1->signedflag = 0;
                break;
            default:
                ep1 = makenode(en_mod, ep1, ep2);
                break;
            }
            break;
        }
        ep1->constflag = ep1->v.p[0]->constflag &&
            ep1->v.p[1]->constflag;
    }
    *node = ep1;
    return tp1;
}

TYP            *
addops(node)

/*
 * addops handles the addition and subtraction operators.
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2, *ep3;
    TYP            *tp1, *tp2;
    int             oper;

    tp1 = multops(&ep1);
    if (tp1 == NULL)
        return NULL;
    while (lastst == plus || lastst == minus) {
        oper = (lastst == plus ? 1 : 0);
        getsym();
        tp2 = multops(&ep2);
        if (tp2 == NULL) {
            error(ERR_IDEXPECT, NULL);
            *node = ep1;
            return tp1;
        }
        if (IS_CPLX(tp1) || IS_CPLX(tp2)) {
            tp1 = cplx_binop(oper ? '+' : '-', &ep1, tp1, &ep2, tp2);
            continue;
        }
        if (tp1->type == bt_pointer) {
            if (tp2->type != bt_pointer) {
                int             stride;

                tp2 = ptr_index(&ep2, tp2);
                tp2 = forcefit(NULL, &stdint, &ep2, tp2);
                stride = pointer_stride(tp1->btp);
                if (stride > 1) {
                    ep3 = makenode(en_icon, (long) stride, NULL);
                    ep3->constflag = 1;
                    ep2 = makenode(en_mul, ep3, ep2);
                    ep2->constflag = ep2->v.p[1]->constflag;
                }
            }
        }
        else if (tp2->type == bt_pointer) {
            if (tp1->type != bt_pointer) {
                int             stride;

                tp1 = ptr_index(&ep1, tp1);
                tp1 = forcefit(NULL, &stdint, &ep1, tp1);
                stride = pointer_stride(tp2->btp);
                if (stride > 1) {
                    ep3 = makenode(en_icon, (long) stride, NULL);
                    ep3->constflag = 1;
                    ep1 = makenode(en_mul, ep3, ep1);
                    ep1->constflag = ep1->v.p[1]->constflag;
                }
            }
        }
        tp1 = forcefit(&ep1, tp1, &ep2, tp2);
        switch (tp1->type) {
        case bt_pointer:
            ep1 = makenode(oper ? en_add : en_sub, ep1, ep2);
            if (tp2->type == bt_pointer && !oper) {
                ep3 = makenode(en_icon, (long) pointer_stride(tp1->btp), NULL);
                ep3->constflag = 1;
                ep1 = makenode(en_div, ep1, ep3);
                tp1 = &stdint;
            }
            break;
        case bt_float:
            ep1 = makenode(oper ? en_fadds : en_fsubs, ep1, ep2);
            break;
        case bt_double:
            ep1 = makenode(oper ? en_faddd : en_fsubd, ep1, ep2);
            break;
        case bt_ulonglong:
            ep1 = makenode(oper ? en_ulladd : en_ullsub, ep1, ep2);
            ep1->signedflag = 0;
            break;
        case bt_longlong:
            ep1 = makenode(oper ? en_lladd : en_llsub, ep1, ep2);
            break;
        default:
            ep1 = makenode(oper ? en_add : en_sub, ep1, ep2);
            break;
        }
        ep1->constflag = ep1->v.p[0]->constflag &&
            ep1->v.p[1]->constflag;
    }
    *node = ep1;
    return tp1;
}

TYP            *
shiftop(node)

/*
 * shiftop handles the shift operators << and >>.
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2;
    TYP            *tp1, *tp2;
    int             oper;

    tp1 = addops(&ep1);
    if (tp1 == NULL)
        return NULL;
    while (lastst == lshift || lastst == rshift) {
        oper = (lastst == lshift);
        getsym();
        tp2 = addops(&ep2);
        if (tp2 == NULL)
            error(ERR_IDEXPECT, NULL);
        else {
            /*
             * C99 6.5.7: each operand is promoted on its own; the result
             * has the left operand's type.  A long long count is cut to
             * 32 bits, and a long long left operand keeps its type.
             */
            if (is_ll_type(tp2)) {
                ep2 = makenode(en_llcl, ep2, NULL);
                tp2 = &stdint;
            }
            if (!is_ll_type(tp1)) {
                /*
                 * forcefit only checks the operands here: its usual
                 * arithmetic conversion made b << (unsigned) n unsigned,
                 * so b << n <= 65536 compared unsigned.
                 */
                (void) forcefit(&ep1, tp1, &ep2, tp2);
                tp1 = unary_promote(tp1);
            }
            ep1 = makenode(oper ? en_lsh : en_rsh, ep1, ep2);
            /*
             * SAS/C F.3.5: signed >> is arithmetic.  Unsigned >> must be
             * logical (LS); signedflag selects ASR vs LSR in GenCode.
             */
            if (!oper) {
                if (tp1->type == bt_unsigned || tp1->type == bt_uchar
                    || tp1->type == bt_ushort || tp1->type == bt_ulong
                    || tp1->type == bt_ulonglong)
                    ep1->signedflag = 0;
                else
                    ep1->signedflag = 1;
            }
            ep1->constflag = ep1->v.p[0]->constflag &&
                ep1->v.p[1]->constflag;
        }
    }
    *node = ep1;
    return tp1;
}

TYP            *
relation(node)

/*
 * relation handles the relational operators < <= > and >=.
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2;
    TYP            *tp1, *tp2;
    enum e_node     nt;
    int             both_unarrow;

    tp1 = shiftop(&ep1);
    if (tp1 == NULL)
        return NULL;
    for (;;) {
        switch (lastst) {

        /*
         * Signed here; the operand types after the usual arithmetic
         * conversions decide below.  Taking tp1 before them compared
         * unsigned char < long unsigned (u < -5 was true).
         */
        case lt:
            nt = en_lt;
            break;
        case gt:
            nt = en_gt;
            break;
        case leq:
            nt = en_le;
            break;
        case geq:
            nt = en_ge;
            break;
        default:
            goto fini;
        }
        getsym();
        tp2 = shiftop(&ep2);
        if (tp2 == NULL)
            error(ERR_IDEXPECT, NULL);
        else if (IS_CPLX(tp1) || IS_CPLX(tp2)) {
            error(ERR_MISMATCH, NULL);      /* complex has no order */
            tp1 = &stdint;
        }
        else {
            /* both unsigned char / short: both >= 0, unsigned is exact */
            both_unarrow = (tp1->type == bt_uchar || tp1->type == bt_ushort)
                && (tp2->type == bt_uchar || tp2->type == bt_ushort);
            tp1 = forcefit(&ep1, tp1, &ep2, tp2);
            /*
             * The usual arithmetic conversions decide signedness:
             * int < unsigned, unsigned long and unsigned long long
             * compare unsigned, as do pointers (addresses).
             */
            /*
             * uchar / ushort: both sides stayed that narrow unsigned
             * type (each is >= 0), so unsigned is right and also fits a
             * cmp.b / cmp.w.
             */
            if (tp1->type == bt_unsigned || tp1->type == bt_ulong
                || tp1->type == bt_ulonglong || tp1->type == bt_pointer
                || tp1->type == bt_uchar || tp1->type == bt_ushort
                || both_unarrow) {
                switch (nt) {
                case en_lt: nt = en_ult; break;
                case en_gt: nt = en_ugt; break;
                case en_le: nt = en_ule; break;
                case en_ge: nt = en_uge; break;
                default: break;
                }
            }
            ep1 = makenode(nt, ep1, ep2);
            ep1->constflag = ep1->v.p[0]->constflag &&
                ep1->v.p[1]->constflag;
            tp1 = &stdint;      /* a comparison is an int */
        }
    }
fini:
    *node = ep1;
    return tp1;
}

TYP            *
equalops(node)

/*
 * equalops handles the equality and inequality operators.
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2;
    TYP            *tp1, *tp2;
    enum e_sym      lastoper;

    tp1 = relation(&ep1);
    if (tp1 == NULL)
        return NULL;
    while (lastst == eq || lastst == neq) {
        lastoper = lastst;
        getsym();
        tp2 = relation(&ep2);
        if (tp2 == NULL)
            error(ERR_IDEXPECT, NULL);
        else if (IS_CPLX(tp1) || IS_CPLX(tp2)) {
            tp1 = cplx_binop(lastoper == eq ? '=' : '!', &ep1, tp1, &ep2, tp2);
        }
        else {
            tp1 = forcefit(&ep1, tp1, &ep2, tp2);
            ep1 = makenode(lastoper == eq ? en_eq : en_ne, ep1, ep2);
            ep1->constflag = ep1->v.p[0]->constflag &&
                ep1->v.p[1]->constflag;
            tp1 = &stdint;
        }
    }
    *node = ep1;
    return tp1;
}

/*
 * Lower-precedence parsers for binop(); numeric levels avoid a function-
 * pointer parameter type that AC cannot parse in K&R declarations.
 */
#define BINLEVEL_EQUAL  0
#define BINLEVEL_BITAND 1
#define BINLEVEL_BITXOR 2
#define BINLEVEL_BITOR  3
#define BINLEVEL_ANDOP  4

TYP *expr_bitand(struct enode **);
TYP *bitxor(struct enode **);
TYP *expr_bitor(struct enode **);
TYP *andop(struct enode **);

static TYP *
parse_binlevel(level, node)
    int level;
    struct enode **node;
{
    switch (level) {
    case BINLEVEL_EQUAL:
        return equalops(node);
    case BINLEVEL_BITAND:
        return expr_bitand(node);
    case BINLEVEL_BITXOR:
        return bitxor(node);
    case BINLEVEL_BITOR:
        return expr_bitor(node);
    case BINLEVEL_ANDOP:
        return andop(node);
    default:
        return NULL;
    }
}

TYP *
binop(node, level, nt, sy)

/*
 * binop is a common routine to handle all of the legwork and error checking
 * for bitand, bitor, bitxor, andop, and orop.
 */
struct enode  **node;
int             level;
enum e_node     nt;
enum e_sym      sy;

{
    struct enode   *ep1, *ep2;
    TYP            *tp1, *tp2;

    tp1 = parse_binlevel(level, &ep1);
    if (tp1 == NULL)
        return NULL;
    while (lastst == sy) {
        getsym();
        tp2 = parse_binlevel(level, &ep2);
        if (tp2 == NULL)
            error(ERR_IDEXPECT, NULL);
        else {
            if ( sy != land && sy != lor )
                tp1 = forcefit(&ep1, tp1, &ep2, tp2);
            else {
                if (IS_CPLX(tp1))
                    cplx_truth(&ep1, tp1);
                if (IS_CPLX(tp2))
                    cplx_truth(&ep2, tp2);
                tp1 = &stdint;
            }
            ep1 = makenode(nt, ep1, ep2);
            ep1->constflag = ep1->v.p[0]->constflag &&
                ep1->v.p[1]->constflag;
        }
    }
    *node = ep1;
    return tp1;
}

TYP            *
expr_bitand(node)

/*
 * the bitwise and operator...
 */
    struct enode  **node;
{
    return binop(node, BINLEVEL_EQUAL, en_and, sym_and);
}

TYP            *
bitxor(node)
    struct enode  **node;
{
    return binop(node, BINLEVEL_BITAND, en_xor, uparrow);
}

TYP            *
expr_bitor(node)
    struct enode  **node;
{
    return binop(node, BINLEVEL_BITXOR, en_or, sym_or);
}

TYP            *
andop(node)
    struct enode  **node;
{
    return binop(node, BINLEVEL_BITOR, en_land, land);
}

TYP            *
orop(node)
    struct enode  **node;
{
    return binop(node, BINLEVEL_ANDOP, en_lor, lor);
}

/*
 * A 64-bit index or offset added to a pointer: pointers are 32 bits, so
 * only its low half counts.
 */
static TYP *
ptr_index(node, tp)
    struct enode  **node;
    TYP            *tp;
{
    if (tp != NULL
        && (tp->type == bt_longlong || tp->type == bt_ulonglong)) {
        *node = makenode(en_llcl, *node, NULL);
        return &stdint;
    }
    return tp;
}

/* C89 3.2.2.1: a function used as a value is a pointer to it */
static TYP     *
fn_decay(tp)
    TYP            *tp;
{
    TYP            *p;

    if (tp->type != bt_func && tp->type != bt_ifunc)
        return tp;
    p = maketype(bt_pointer, 4);
    p->btp = tp;
    return p;
}

TYP            *
conditional(node)

/*
 * this routine processes the hook operator.
 */
    struct enode  **node;
{
    TYP            *tp1, *tp2, *tp3;
    struct enode   *ep1, *ep2, *ep3;

    tp1 = orop(&ep1);   /* get condition */
    if (tp1 == NULL)
        return NULL;
    if (lastst == hook && IS_CPLX(tp1))
        cplx_truth(&ep1, tp1);
    if (lastst == hook) {
        getsym();
        if ((tp2 = expression(&ep2)) == NULL) {
            error(ERR_IDEXPECT, NULL);
            goto cexit;
        }
        needpunc(colon);
        if ((tp3 = conditional(&ep3)) == NULL) {
            error(ERR_IDEXPECT, NULL);
            goto cexit;
        }
        tp2 = fn_decay(tp2);
        tp3 = fn_decay(tp3);
        switch (tp2->type) {
        case bt_float:
        case bt_double:
        case bt_struct:
        case bt_union:
            break;
        default:
            tp2 = forcefit(NULL, &stdint, &ep2, tp2);
            break;
        }

        switch (tp3->type) {
        case bt_float:
        case bt_double:
        case bt_struct:
        case bt_union:
            break;
        default:
            tp3 = forcefit(NULL, &stdint, &ep3, tp3);
            break;
        }

        if (IS_CPLX(tp2) || IS_CPLX(tp3))
            tp1 = cplx_cond(&ep2, tp2, &ep3, tp3);
        else
            tp1 = forcefit(&ep2, tp2, &ep3, tp3);
        ep2 = makenode(en_void, ep2, ep3);
        ep1 = makenode(en_cond, ep1, ep2);
    }
cexit:
    *node = ep1;
    return tp1;
}

/*
 * Assignment with an operator: a op= b, ++a, bit-field stores.
 *
 * C evaluates a once and computes in the common type of a and b, then
 * converts to a's type.  GenCode's en_as* nodes do that for integers of
 * one width.  op_assign() handles the rest (floating point, bit-fields,
 * _Bool, 64-bit quotients) as a = (type of a) (a op b), where a's address
 * is used twice; lv_once() saves it in a hidden pointer first when
 * reading it again could have an effect or give another address.
 */
extern int      in_function, lc_complit;

#define IS_FLT(t)   ((t)->type == bt_float || (t)->type == bt_double)

/* No side effects; no loads either (their value may change) unless MEM. */
static int
quiet_expr(n, mem)
    struct enode   *n;
    int             mem;
{
    if (n == NULL)
        return 1;
    switch (n->nodetype) {
    case en_icon: case en_fcon: case en_labcon: case en_nacon:
    case en_autocon:
        return 1;
    case en_b_ref: case en_w_ref: case en_l_ref: case en_ub_ref:
    case en_uw_ref: case en_ul_ref: case en_ll_ref: case en_ull_ref:
    case en_f_ref: case en_d_ref:
        return mem && quiet_expr(n->v.p[0], mem);
    case en_cbw: case en_cbl: case en_cwl: case en_clf: case en_cld:
    case en_cfd: case en_cdf: case en_cfl: case en_cdl: case en_cbll:
    case en_cwll: case en_clll: case en_cull: case en_llcl: case en_llcul:
    case en_uminus: case en_compl: case en_not: case en_fnegd:
    case en_fnegs:
        return quiet_expr(n->v.p[0], mem);
    case en_add: case en_uadd: case en_sub: case en_usub:
    case en_mul: case en_umul: case en_div: case en_udiv:
    case en_mod: case en_umod: case en_lsh: case en_rsh:
    case en_and: case en_or: case en_xor:
    case en_lladd: case en_ulladd: case en_llsub: case en_ullsub:
    case en_llmul: case en_ullmul:
    case en_faddd: case en_fsubd: case en_fmuld: case en_fdivd:
    case en_fadds: case en_fsubs: case en_fmuls: case en_fdivs:
        return quiet_expr(n->v.p[0], mem) && quiet_expr(n->v.p[1], mem);
    }
    return 0;
}

static struct enode *
copy_ref(n)
    struct enode   *n;
{
    struct enode   *c;

    c = (struct enode *) xalloc(SZ_ENODE);
    memcpy((char *) c, (char *) n, SZ_ENODE);
    return c;
}

/*
 * *LV will be used twice, with RHS (or NULL) evaluated in between.  If its
 * address must be kept, *LV becomes a reference through a hidden local and
 * the assignment to that local is returned, to go first; else NULL.
 */
static struct enode *
lv_once(lv, rhs)
    struct enode  **lv, *rhs;
{
    struct enode   *ref, *ptr, *init;
    TYP            *tp;
    int             base;

    ref = *lv;
    if (!in_function || ref->nodetype < en_b_ref || ref->nodetype > en_d_ref
        || quiet_expr(ref->v.p[0], quiet_expr(rhs, 1)))
        return NULL;
    /* a slot below every local, as compound_literal() (Init.c) */
    base = lc_auto > lc_complit ? lc_auto : lc_complit;
    base = ((base + 1) & ~1) + 4;
    lc_complit = base;
    if (lc_complit > lc2_auto)
        lc2_auto = lc_complit;
    tp = maketype(bt_pointer, 4);
    tp->btp = &stdchar;
    ptr = makenode(en_autocon, -(long) base, NULL);
    (void) deref(&ptr, tp);
    init = makenode(en_assign, ptr, ref->v.p[0]);
    ref = copy_ref(ref);
    ref->v.p[0] = copy_ref(ptr);
    *lv = ref;
    return init;
}

#define BF_VALUE    7       /* signedflag of an en_void: (store, field) */

/* EP's value is not wanted: do not read back a bit-field just stored. */
struct enode   *
no_value(ep)
    struct enode   *ep;
{
    struct enode   *n;

    n = ep;
    while (n != NULL && (n->nodetype == en_and || n->nodetype == en_rsh
                         || n->nodetype == en_add || n->nodetype == en_sub)
           && n->v.p[1] != NULL && n->v.p[1]->nodetype == en_icon)
        n = n->v.p[0];
    if (n == NULL || n->nodetype != en_void)
        return ep;
    if (n->signedflag == BF_VALUE)
        return n->v.p[0];
    n->v.p[1] = no_value(n->v.p[1]);
    return n;
}

/* Store RV in the bit-field LV; the value is the field's, not the word's. */
static struct enode *
bf_store(lv, rv)
    struct enode   *lv, *rv;
{
    struct enode   *init, *ep;

    init = lv_once(&lv, rv);
    ep = bf_assign(lv, rv);
    ep = makenode(en_void, ep, bf_rvalue(copy_ref(lv)));
    ep->signedflag = BF_VALUE;
    return init == NULL ? ep : makenode(en_void, init, ep);
}

/* *L op R in their common type, which is returned.  '<' and '>' shift. */
static TYP     *
arith_node(c, l, tl, r, tr)
    int             c;
    struct enode  **l, *r;
    TYP            *tl, *tr;
{
    enum e_node     nt;
    int             k, uns;

    if (c == '<' || c == '>') {
        if (is_ll_type(tr)) {
            r = makenode(en_llcl, r, NULL);
            tr = &stdint;
        }
        if (!is_ll_type(tl)) {
            (void) forcefit(l, tl, &r, tr);
            tl = unary_promote(tl);
        }
    }
    else
        tl = forcefit(l, tl, &r, tr);
    k = tl->type == bt_float ? 0 : tl->type == bt_double ? 1
        : tl->type == bt_longlong ? 2 : tl->type == bt_ulonglong ? 3 : 4;
    uns = tl->type == bt_unsigned || tl->type == bt_ulong
        || tl->type == bt_uchar || tl->type == bt_ushort || k == 3;
    if (k < 2 && strchr("+-*/", c) == NULL)
        error(ERR_MISMATCH, NULL);
    switch (c) {
    case '+':
        nt = k == 0 ? en_fadds : k == 1 ? en_faddd : k == 2 ? en_lladd
            : k == 3 ? en_ulladd : en_add;
        break;
    case '-':
        nt = k == 0 ? en_fsubs : k == 1 ? en_fsubd : k == 2 ? en_llsub
            : k == 3 ? en_ullsub : en_sub;
        break;
    case '*':
        nt = k == 0 ? en_fmuls : k == 1 ? en_fmuld : k == 2 ? en_llmul
            : k == 3 ? en_ullmul : uns ? en_umul : en_mul;
        break;
    case '/':
        nt = k == 0 ? en_fdivs : k == 1 ? en_fdivd : k == 2 ? en_lldiv
            : k == 3 ? en_ulldiv : uns ? en_udiv : en_div;
        break;
    case '%':
        nt = k == 2 ? en_llmod : k == 3 ? en_ullmod : uns ? en_umod : en_mod;
        break;
    case '<':
        nt = en_lsh;
        break;
    case '>':
        nt = en_rsh;
        break;
    case '&':
        nt = en_and;
        break;
    case '|':
        nt = en_or;
        break;
    default:
        nt = en_xor;
        break;
    }
    *l = makenode(nt, *l, r);
    if (uns)
        (*l)->signedflag = 0;
    return tl;
}

/* LV op= R, computed as LV = LV op R with LV's address evaluated once */
static struct enode *
op_assign(c, lv, tp, r, tr)
    int             c;
    struct enode   *lv, *r;
    TYP            *tp, *tr;
{
    struct enode   *init, *val;
    TYP            *tv;

    init = lv_once(&lv, r);
    val = copy_ref(lv);
    if (is_bf_lvalue(lv)) {
        val = bf_rvalue(val);
        tv = arith_node(c, &val, tp, r, tr);
        tv = asforcefit(NULL, tp, &val, tv);
        tv = ptr_index(&val, tv);
        (void) forcefit(NULL, &stdint, &val, tv);
        val = bf_store(lv, val);
    }
    else {
        tv = arith_node(c, &val, tp, r, tr);
        (void) asforcefit(&lv, tp, &val, tv);
        val = makenode(en_assign, lv, val);
    }
    return init == NULL ? val : makenode(en_void, init, val);
}

/* bf++ and bf--: the old value is the new one, stepped back */
static struct enode *
bf_postinc(lv, tp, dec)
    struct enode   *lv;
    TYP            *tp;
    int             dec;
{
    struct enode   *ep;
    long            mask;
    int             wid;

    wid = (int) lv->size - 256;
    mask = wid >= 32 ? (long) 0xFFFFFFFFUL : (1L << wid) - 1L;
    ep = op_assign(dec ? '-' : '+', lv, tp, makenode(en_icon, 1L, NULL),
                  &stdint);
    ep = makenode(dec ? en_add : en_sub, ep, makenode(en_icon, 1L, NULL));
    return makenode(en_and, ep, makenode(en_icon, mask, NULL));
}

/* The operator of an assignment, '=' for a plain one */
static int
as_oper(op, op2)
    enum e_node     op, op2;
{
    switch (op) {
    case en_assign:
        break;
    case en_asadd:
        return '+';
    case en_assub:
        return '-';
    case en_asmul: case en_asumul:
        return '*';
    case en_asdiv: case en_asudiv:
        return '/';
    case en_asmod: case en_asumod:
        return '%';
    case en_aslsh:
        return '<';
    case en_asrsh:
        return '>';
    case en_asand:
        return '&';
    case en_asor:
        return '|';
    default:
        return '^';
    }
    switch (op2) {
    case en_fadds: case en_faddd:
        return '+';
    case en_fsubs: case en_fsubd:
        return '-';
    case en_fmuls: case en_fmuld:
        return '*';
    case en_fdivs: case en_fdivd:
        return '/';
    case en_fmods: case en_fmodd:
        return '%';
    }
    return '=';
}

TYP            *
asnop(node)

/*
 * asnop handles the assignment operators. currently only the simple
 * assignment is implemented.
 */
    struct enode  **node;
{
    struct enode   *ep1, *ep2, *ep3;
    TYP            *tp1, *tp2;
    enum e_node     op, op2;
    int             c;

    tp1 = conditional(&ep1);
    if (tp1 == NULL)
        return NULL;
    op2 = en_void;
    for (;;) {
        switch (lastst) {
        case assign:
            op = en_assign;
    ascomm:
            getsym();
            tp2 = asnop(&ep2);
    ascomm2:
            if (tp2 == NULL) {
                error(ERR_LVALUE, NULL);
            }
            else if (IS_CPLX(tp1)) {
                /* z = x, z += x, ...: z = (z op x), converted to z's type */
                if (op != en_assign || op2 != en_void) {
                    struct enode   *val;
                    int             c;

                    c = (op == en_asadd || op2 == en_fadds || op2 == en_faddd) ? '+'
                        : (op == en_assub || op2 == en_fsubs || op2 == en_fsubd) ? '-'
                        : (op == en_asmul || op2 == en_fmuls || op2 == en_fmuld) ? '*'
                        : (op == en_asdiv || op2 == en_fdivs || op2 == en_fdivd) ? '/'
                        : 0;
                    if (c == 0) {
                        error(ERR_MISMATCH, NULL);
                        break;
                    }
                    val = ep1;
                    tp2 = cplx_binop(c, &val, tp1, &ep2, tp2);
                    ep2 = val;
                }
                if (!(IS_CPLX(tp2) && tp2->cplx == tp1->cplx))
                    tp2 = asforcefit(NULL, tp1, &ep2, tp2);
                tp1 = deref(&ep1, tp1);
                deref(&ep2, tp1);
                ep1 = makenode(en_assign, ep1, ep2);
            }
            else if (tp1->type == bt_struct || tp1->type == bt_union) {
                if (op != en_assign || tp1->type != tp2->type)
                    error(ERR_LVALUE, NULL);
                else {
                    tp1 = deref(&ep1, tp1);
                    tp2 = deref(&ep2, tp2);
                    tp1 = asforcefit(&ep1, tp1, &ep2, tp2);
                    ep1 = makenode(op, ep1, ep2);
                }
            }
            else if (is_bf_lvalue(ep1) && op == en_assign && op2 == en_void) {
                if (is_bf_lvalue(ep2))
                    ep2 = bf_rvalue(ep2);
                /* Convert RHS only - LHS carries bitfield pos/width markers. */
                if (tp1->type == bt_bool)
                    tp2 = asforcefit(NULL, tp1, &ep2, tp2);
                tp2 = ptr_index(&ep2, tp2);
                forcefit(NULL, &stdint, &ep2, tp2);
                ep1 = bf_store(ep1, ep2);
            }
            else if (!lvalue(ep1)) {
                error(ERR_LVALUE, NULL);
            }
            else {
                if (is_bf_lvalue(ep2))
                    ep2 = bf_rvalue(ep2);
                c = as_oper(op, op2);
                if (c != '=' && tp1->type != bt_pointer
                    && (is_bf_lvalue(ep1) || tp1->type == bt_bool
                        || IS_FLT(tp1) || IS_FLT(tp2)
                        || ((c == '/' || c == '%') && is_ll_type(tp2)
                            && tp1->type != tp2->type
                            && tp1->type != bt_ulonglong)))
                    ep1 = op_assign(c, ep1, tp1, ep2, tp2);
                else if ((c == '*' || c == '/' || c == '%')
                         && !is_ll_type(tp1)) {
                    /* a 32-bit operation in the common type */
                    int             uns;

                    tp2 = ptr_index(&ep2, tp2);
                    uns = tp1->type == bt_unsigned || tp1->type == bt_ulong
                        || tp2->type == bt_unsigned || tp2->type == bt_ulong;
                    (void) asforcefit(NULL, uns ? &stdunsigned : &stdint,
                                      &ep2, tp2);
                    ep1 = makenode(c == '*' ? (uns ? en_asumul : en_asmul)
                                   : c == '/' ? (uns ? en_asudiv : en_asdiv)
                                   : uns ? en_asumod : en_asmod, ep1, ep2);
                }
                else if (op2 == en_void) {
                    tp1 = asforcefit(&ep1, tp1, &ep2, tp2);
                    ep1 = makenode(op, ep1, ep2);
                    if (op == en_asrsh) {
                        if (tp1->type == bt_unsigned
                            || tp1->type == bt_uchar
                            || tp1->type == bt_ushort
                            || tp1->type == bt_ulong
                            || tp1->type == bt_ulonglong)
                            ep1->signedflag = 0;
                        else
                            ep1->signedflag = 1;
                    }
                }
                else {
                    tp1 = asforcefit(&ep1, tp1, &ep2, tp2);
                    ep3 = makenode(op2, ep1, ep2);
                    ep1 = makenode(en_assign, ep1, ep3);
                }
            }
            break;
        case asplus:
            switch (tp1->type) {
            case bt_float:
                op = en_assign;
                op2 = en_fadds;
                break;
            case bt_double:
                op = en_assign;
                op2 = en_faddd;
                break;
            default:
                op = en_asadd;
                break;
            }
    ascomm3:
            getsym();
            tp2 = asnop(&ep2);
            if (tp1->type == bt_pointer) {
                int             stride;

                tp2 = ptr_index(&ep2, tp2);
                stride = pointer_stride(tp1->btp);
                if (stride > 1) {
                    ep3 = makenode(en_icon, (long) stride, NULL);
                    ep2 = makenode(en_mul, ep2, ep3);
                }
            }
            goto ascomm2;
        case asminus:
            switch (tp1->type) {
            case bt_float:
                op = en_assign;
                op2 = en_fsubs;
                break;
            case bt_double:
                op = en_assign;
                op2 = en_fsubd;
                break;
            default:
                op = en_assub;
                break;
            }
            goto ascomm3;
        case astimes:
            switch (tp1->type) {
            case bt_float:
                op = en_assign;
                op2 = en_fmuls;
                break;
            case bt_double:
                op = en_assign;
                op2 = en_fmuld;
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
            case bt_ulong:
            case bt_ulonglong:
                op = en_asumul;
                break;
            default:
                op = en_asmul;
                break;
            }
            goto ascomm;
        case asdivide:
            switch (tp1->type) {
            case bt_float:
                op = en_assign;
                op2 = en_fdivs;
                break;
            case bt_double:
                op = en_assign;
                op2 = en_fdivd;
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
            case bt_ulong:
            case bt_ulonglong:
                op = en_asudiv;
                break;
            default:
                op = en_asdiv;
                break;
            }
            goto ascomm;
        case asmodop:
            switch (tp1->type) {
            case bt_float:
                op = en_assign;
                op2 = en_fmods;
                break;
            case bt_double:
                op = en_assign;
                op2 = en_fmodd;
                break;
            case bt_unsigned:
            case bt_uchar:
            case bt_ushort:
            case bt_ulong:
            case bt_ulonglong:
                op = en_asumod;
                break;
            default:
                op = en_asmod;
                break;
            }
            goto ascomm;
        case aslshift:
            op = en_aslsh;
            goto ascomm;
        case asrshift:
            op = en_asrsh;
            goto ascomm;
        case asand:
            op = en_asand;
            goto ascomm;
        case asor:
            op = en_asor;
            goto ascomm;
        case aseor:
            op = en_aseor;
            goto ascomm;
        default:
            goto asexit;
        }
    }
asexit:
    *node = ep1;
    return tp1;
}

TYP            *
exprnc(node)

/*
 * evaluate an expression where the comma operator is not legal.
 */
    struct enode  **node;
{
    TYP            *tp;

    tp = asnop(node);
    if (tp == NULL)
        *node = NULL;
    return tp;
}

TYP            *
commaop(node)

/*
 * evaluate the comma operator. comma operators are kept as void nodes.
 */
    struct enode  **node;
{
    TYP            *tp1;
    struct enode   *ep1, *ep2;

    tp1 = asnop(&ep1);
    if (tp1 == NULL)
        return NULL;
    if (lastst == comma) {
        getsym();
        tp1 = commaop(&ep2);
        if (tp1 == NULL) {
            error(ERR_IDEXPECT, NULL);
            goto coexit;
        }
        ep1 = makenode(en_void, no_value(ep1), ep2);
    }
coexit:
    *node = ep1;
    return tp1;
}

TYP            *
expression(node)

/*
 * evaluate an expression where all operators are legal.
 */
    struct enode  **node;
{
    TYP            *tp;

    tp = commaop(node);
    if (tp == NULL)
        *node = NULL;
    return tp;
}
