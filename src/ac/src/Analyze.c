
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
 * $Log:	Analyze.c,v $
 * Revision 3.33  90/04/04  02:25:11  lionel
 * Added unsigned multiply, divide, and modulo expression handling.
 * 
 * Revision 3.32  90/02/03  16:22:48  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Analyze.c
 * 
 * This module will step through the parse tree and find all optimizable
 * expressions. at present these expressions are limited to expressions that
 * are valid throughout the scope of the function. the list of optimizable
 * expressions is:
 * 
 * Constants, global and static addresses, auto addresses, contents of auto
 * addresses.
 * 
 * Contents of auto addresses are valid only if the address is never referred to
 * without dereferencing.
 * 
 * Scan will build a list of optimizable expressions which opt1 will replace
 * during the second optimization pass.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

extern struct amode push[], pop[];
extern struct amode *gen_expr(), *makedreg(), *makeareg(), *make_mask();
extern struct amode *make_frame_ref();

#ifdef  GENERATE_DBX
extern char    *dbx_addreg();

#endif
extern char    *xalloc();

extern int      lvo_a6_saved;
extern char    *pragma_base_of();
static int      scan_libcall;
extern int      fn_saveds_near();
extern int      fn_asm_direct();   /* GenStmt.c: -data=near __saveds */
extern void     gen_load_a4();

int             desire(struct cse *csp);

static struct cse *olist;   /* list of optimizable expressions */

/*
 * True when ep is the frame slot of an __asm register __dN/__aN
 * parameter.  Those already live in a register on entry: using the name
 * as a value (return base) is not "&local", so voidauto must not drop
 * the lvalue CSE that keeps the arrival register.  Not for the automatic
 * register arguments of __regargs and static functions: there &param is
 * a real address, and the parameter must then live in its frame slot
 * (strtol's conv(..., base, ...) passed &base to a helper while base
 * stayed in D2 and the slot was never written).
 */
static int
ra_is_reg_param_autocon(ep)
    struct enode   *ep;
{
    SYM            *sp;
    int             r;

    if (ep == NULL || ep->nodetype != en_autocon || lastfunc == NULL
        || lastfunc->tp == NULL || !fn_has_regparms(lastfunc)
        || !fn_asm_direct(lastfunc))
        return 0;
    for (sp = lastfunc->tp->lst.head; sp != NULL; sp = sp->next) {
        r = fn_param_reg(lastfunc, sp);
        if (r >= 0 && sp->value.i == ep->v.i)
            return 1;
    }
    return 0;
}

int
equalnode(register struct enode *node1, register struct enode *node2)

/*
 * equalnode will return 1 if the expressions pointed to by node1 and node2
 * are equivalent.
 */
{
    if (node1 == NULL || node2 == NULL)
        return FALSE;

    if (node1->nodetype != node2->nodetype)
        return FALSE;

    if (node1->v.i == node2->v.i) {
        if (node1->nodetype == en_icon || node1->nodetype == en_labcon ||
        node1->nodetype == en_nacon || node1->nodetype == en_autocon)
            return TRUE;
    }

    if (lvalue(node1) && equalnode(node1->v.p[0], node2->v.p[0]))
        return TRUE;

    return FALSE;
}

struct cse     *
searchnode(register struct enode *node)

/*
 * searchnode will search the common expression table for an entry that
 * matches the node passed and return a pointer to it.
 */
{
    register struct cse *csp;

    for (csp = olist; csp != NULL; csp = csp->next)
        if (equalnode(node, csp->exp))
            return csp;

    return NULL;
}

struct enode   *
copynode(struct enode *node)

/*
 * copy the node passed into a new enode so it wont get corrupted during
 * substitution.
 */
{
    struct enode   *temp;

    if (node == NULL)
        return NULL;
    temp = (struct enode *) xalloc(SZ_ENODE);
    temp->nodetype = node->nodetype;
    temp->v.p[0] = node->v.p[0];
    temp->v.p[1] = node->v.p[1];
    return temp;
}

/*
 * Weight of one use: 1 outside loops, times 8 per enclosing loop (scan),
 * so a variable used in an inner loop wins a register over one used a few
 * times in straight-line code.
 */
static int      scan_weight = 1;

/*
 * How often the code being scanned is likely to run, FREQ_ONE being once
 * per call: times 32 per loop, and shared out between the
 * arms of an if, ?:, && and ||.  It only decides which variables come
 * first for the registers; whether one is worth a register at all is still
 * counted in uses (size).  zlib's longest_match kept a limit it compares
 * once per match in D7 and the chain it follows for every candidate on
 * the stack.
 */
#define FREQ_ONE        512L
#define FREQ_LOOP       32L
#define FREQ_MAX        8388608L        /* 128 uses still fit 31 bits */
#define PROB_ONE        256L
static long     scan_freq = FREQ_ONE;
static int      scan_call;      /* a call, or a goto-less asm, was seen */

static long
freq_share(f, prob)
    long            f, prob;
{
    f = f * prob / PROB_ONE;
    return f > 0 ? f : 1L;
}

static long
freq_loop(f)
    long            f;
{
    return f >= FREQ_MAX / FREQ_LOOP ? FREQ_MAX : f * FREQ_LOOP;
}

/* chance, of PROB_ONE, that a condition holds: a half for each test */
static long
cond_prob(ep)
    struct enode   *ep;
{
    long            a, b;

    if (ep == NULL)
        return PROB_ONE / 2;
    switch (ep->nodetype) {
    case en_icon:
        return ep->v.i != 0 ? PROB_ONE : 0L;
    case en_not:
        return PROB_ONE - cond_prob(ep->v.p[0]);
    case en_land:
        a = cond_prob(ep->v.p[0]);
        b = cond_prob(ep->v.p[1]);
        return a * b / PROB_ONE;
    case en_lor:
        a = PROB_ONE - cond_prob(ep->v.p[0]);
        b = PROB_ONE - cond_prob(ep->v.p[1]);
        return PROB_ONE - a * b / PROB_ONE;
    default:
        return PROB_ONE / 2;
    }
}

/* does the block always leave (1: the loop or function, 2: by continue)? */
static int
block_leaves(block)
    struct snode   *block;
{
    int             a, b;

    for (; block != NULL; block = block->next) {
        switch (block->stype) {
        case st_return:
        case st_break:
        case st_goto:
            return 1;
        case st_continue:
            return 2;
        case st_if:
            a = block_leaves(block->s1);
            b = block_leaves(block->s2);
            if (a && b)
                return a > b ? a : b;
            break;
        default:
            break;
        }
    }
    return 0;
}

struct cse     *
enternode(struct enode *node, int duse)

/*
 * enternode will enter a reference to an expression node into the common
 * expression table. duse is a flag indicating whether or not this reference
 * will be dereferenced.
 */
{
    struct cse     *csp;

    if ((csp = searchnode(node)) == NULL) { /* add to tree */
        csp = (struct cse *) xalloc(sizeof(struct cse));
        csp->next = olist;
        csp->uses = scan_weight;
        csp->freq = scan_freq;
        csp->needd = 0L;
        csp->duses = (duse != 0) ? scan_weight : 0;
        csp->exp = copynode(node);
        csp->voidf = FALSE;
        csp->dataop = FALSE;
        olist = csp;
        return csp;
    }
    csp->uses += scan_weight;
    if (csp->freq < 0x3F000000L)
        csp->freq += scan_freq;
    if (duse)
        csp->duses += scan_weight;
    return csp;
}

struct cse     *
voidauto(struct enode *node)

/*
 * voidauto will void an auto dereference node which points to the same auto
 * constant as node.
 */
{
    struct cse     *csp;

    csp = olist;
    while (csp != NULL) {
        if (lvalue(csp->exp) && equalnode(node, csp->exp->v.p[0])) {
            if (csp->voidf)
                return NULL;
            csp->voidf = TRUE;
            return csp;
        }
        csp = csp->next;
    }
    return NULL;
}

/* an index scaled by a constant (i * 4, i << 2), or a constant */
static int
scaled_or_icon(struct enode *ep)
{
    if (ep == NULL)
        return 0;
    if (ep->nodetype == en_icon)
        return 1;
    if ((ep->nodetype == en_mul || ep->nodetype == en_umul
         || ep->nodetype == en_lsh)
        && ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon)
        return 1;
    return 0;
}

/* node, if a variable, is used where the 68000 wants a data register */
static void
need_data(node)
    struct enode   *node;
{
    struct cse     *csp;

    if (node != NULL && (csp = searchnode(node)) != NULL
        && csp->needd < 0x3F000000L)
        csp->needd += scan_freq;
}

/* a variable updated in place costs a read and a write in memory */
static void
use_again(node)
    struct enode   *node;
{
    struct cse     *csp;

    if (node != NULL && (csp = searchnode(node)) != NULL
        && csp->freq < 0x3F000000L)
        csp->freq += scan_freq;
}

/* x * 2, 4 or 8: what an index can scale (68020) */
static int
scaled_index(ep)
    struct enode   *ep;
{
    long            k;

    if (ep == NULL || ep->v.p[1] == NULL || ep->v.p[1]->nodetype != en_icon)
        return 0;
    k = ep->v.p[1]->v.i;
    if (ep->nodetype == en_lsh)
        return k >= 1 && k <= 3;
    return (ep->nodetype == en_mul || ep->nodetype == en_umul)
        && (k == 2 || k == 4 || k == 8);
}

void
scanexpr(struct enode *node, int duse)

/*
 * scanexpr will scan the expression pointed to by node for optimizable
 * subexpressions. when an optimizable expression is found it is entered into
 * the tree. if a reference to an autocon node is scanned the corresponding
 * auto dereferenced node will be voided. duse should be set if the
 * expression will be dereferenced.
 */
{
    struct cse     *csp, *csp1;
    long            f, prob;

    if (node == NULL)
        return;

    switch (node->nodetype) {
    case en_icon:
    case en_labcon:
    case en_nacon:
        enternode(node, duse);
        break;
    case en_autocon:
        /*
         * Stack auto: using the name as a value is like &x, so void the
         * lvalue CSE (cannot keep x in a register).  Register parameters
         * are different: base and base->field are the same arrival
         * register.  voidauto there dropped an __asm A6 library pointer
         * used as both base->field and return base, and the body then
         * used A0 (AmiTLS OpenLib).
         */
        if (ra_is_reg_param_autocon(node))
            break;
        if ((csp = voidauto(node)) != NULL) {
            csp1 = enternode(node, duse);
            csp1->uses = (csp1->duses += csp->uses);
            csp1->freq += csp->freq;
        }
        else
            csp1 = enternode(node, duse);
        csp1->voidf = TRUE;
        break;
    case en_b_ref:
    case en_ub_ref:
    case en_w_ref:
    case en_uw_ref:
    case en_l_ref:
    case en_ul_ref:
        if (node->v.p[0]->nodetype == en_autocon) {
            /*
             * Use caller's duse: under *ptr this is 1 (address-like);
             * a plain load of an int is 0.  Hardcoding 1 made every auto
             * look equally "dereferenced" and defeated A-reg allocation.
             */
            csp = enternode(node, duse);
            csp1 = searchnode(node->v.p[0]);
            if (csp1 != NULL && csp1->voidf)
                csp1 = voidauto(node->v.p[0]);
        }
        else
            scanexpr(node->v.p[0], 1);
        break;

    /*
     * long long is an 8-byte value (hi/lo words), like double/struct -
     * never CSE into a single D-register.
     */
    case en_ll_ref:
    case en_ull_ref:
        scanexpr(node->v.p[0], 1);
        break;

    case en_cbl:
    case en_cbw:
    case en_cwl:
    case en_clf:
    case en_cld:
    case en_cfd:
    case en_cfl:
    case en_cdl:
    case en_cdf:

    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
    case en_llcl:
    case en_llcul:

    case en_info:
        scanexpr(node->v.p[0], duse);
        break;

    case en_uminus:
    case en_compl:
    case en_not:
        scanexpr(node->v.p[0], duse);
        need_data(node->v.p[0]);
        break;

    case en_ainc:
    case en_adec:
    case en_faincs:
    case en_fadecs:
    case en_faincd:
    case en_fadecd:
        /*
         * *p++: the pointer under a dereference is an address, so it
         * wants an A-register ((An)+), as *p does.  Passing 0 here put
         * LHA's match pointers in D4/D5 (move.l Dn,A0 / addq / move.b
         * per byte).
         */
        scanexpr(node->v.p[0], duse);
        scanexpr(node->v.p[1], 0);
        use_again(node->v.p[0]);
        break;

    case en_add:
    case en_sub:
        /*
         * *(p + i * 4): p is an address.  Pass the dereference to the
         * side opposite a scaled index or constant, so a pointer that is
         * only indexed (Proc_8's arrays) gets an A-register and (An,Dn)
         * addressing instead of move.l D6,A0 / add.l D0,A0 per access.
         */
        if (duse) {
            if (scaled_or_icon(node->v.p[1])) {
                scanexpr(node->v.p[0], 1);
                scanexpr(node->v.p[1], 0);
                break;
            }
            if (node->nodetype == en_add && scaled_or_icon(node->v.p[0])) {
                scanexpr(node->v.p[0], 0);
                scanexpr(node->v.p[1], 1);
                break;
            }
            /*
             * *(p + i) with an unscaled (char) index: p[i] keeps the
             * pointer on the left (Expr.c swaps i[p]), so a long ref
             * there is the address (Func_2's strings: move.l D7,A0 per
             * byte before).
             */
            if (node->nodetype == en_add
                && (node->v.p[0]->nodetype == en_l_ref
                    || node->v.p[0]->nodetype == en_ul_ref)
                && node->v.p[1]->nodetype != en_mul
                && node->v.p[1]->nodetype != en_umul
                && node->v.p[1]->nodetype != en_lsh) {
                scanexpr(node->v.p[0], 1);
                scanexpr(node->v.p[1], 0);
                need_data(node->v.p[1]);
                break;
            }
        }
        else if (node->nodetype == en_add
                 && scaled_index(node->v.p[1])
                 && OPT_REF(OPT_OFF_Cpu020) >= 68020) {
            /* &p[i]: lea 0(An,Dn.l*4) */
            scanexpr(node->v.p[0], 1);
            scanexpr(node->v.p[1], 0);
            break;
        }
        scanexpr(node->v.p[0], 0);
        scanexpr(node->v.p[1], 0);
        break;

    /* 64-bit arithmetic: operands may hold CSE'd 32-bit subexpressions. */
    case en_lladd:
    case en_ulladd:
    case en_llsub:
    case en_ullsub:
    case en_llmul:
    case en_ullmul:
    case en_lldiv:
    case en_ulldiv:
    case en_llmod:
    case en_ullmod:
    case en_asadd:
    case en_assub:
    case en_mul:
    case en_umul:
    case en_div:
    case en_udiv:
    case en_lsh:
    case en_rsh:
    case en_mod:
    case en_umod:
    case en_and:
    case en_or:
    case en_xor:
    case en_eq:
    case en_ne:
    case en_gt:
    case en_ugt:
    case en_ge:
    case en_uge:
    case en_lt:
    case en_ult:
    case en_le:
    case en_ule:
    case en_asmul:
    case en_asdiv:
    case en_asmod:
    case en_asumul:
    case en_asudiv:
    case en_asumod:
    case en_aslsh:
    case en_asrsh:
    case en_asand:
    case en_asor:
    case en_aseor:
    case en_void:
    case en_assign:
        /*
         * An assigned local stays a register candidate: repexpr turns
         * every reference, the store included, into the register.  Slots
         * also reached another way are voided by ra_void_aliases.
         */
        scanexpr(node->v.p[0], 0);
        scanexpr(node->v.p[1], 0);
        switch (node->nodetype) {
        case en_asadd:
        case en_assub:
            use_again(node->v.p[0]);
            break;
        case en_and:
        case en_or:
        case en_xor:
        case en_mul:
        case en_umul:
        case en_div:
        case en_udiv:
        case en_mod:
        case en_umod:
        case en_lsh:
        case en_rsh:
            need_data(node->v.p[0]);
            need_data(node->v.p[1]);
            break;
        case en_asmul:
        case en_asdiv:
        case en_asmod:
        case en_asumul:
        case en_asudiv:
        case en_asumod:
        case en_aslsh:
        case en_asrsh:
        case en_asand:
        case en_asor:
        case en_aseor:
            need_data(node->v.p[1]);
            use_again(node->v.p[0]);
            /* the operation needs a data register as its destination */
            if ((csp = searchnode(node->v.p[0])) != NULL)
                csp->dataop = TRUE;
            break;
        default:
            break;
        }
        break;
    case en_land:
    case en_lor:
        scanexpr(node->v.p[0], 0);
        f = scan_freq;
        prob = cond_prob(node->v.p[0]);
        scan_freq = freq_share(f, node->nodetype == en_land
                               ? prob : PROB_ONE - prob);
        scanexpr(node->v.p[1], 0);
        scan_freq = f;
        break;
    case en_cond:
        scanexpr(node->v.p[0], 0);
        f = scan_freq;
        prob = cond_prob(node->v.p[0]);
        if (node->v.p[1] != NULL && node->v.p[1]->nodetype == en_void) {
            scan_freq = freq_share(f, prob);
            scanexpr(node->v.p[1]->v.p[0], 0);
            scan_freq = freq_share(f, PROB_ONE - prob);
            scanexpr(node->v.p[1]->v.p[1], 0);
        }
        else
            scanexpr(node->v.p[1], 0);
        scan_freq = f;
        break;
    case en_fcall:
        scan_call = 1;
        /* a #pragma library call loads A6: allocate saves it once */
        if (node->v.p[0]->nodetype == en_nacon
            && pragma_base_of(node->v.p[0]->v.sp) != NULL)
            scan_libcall += scan_weight;    /* weighted like uses */
        if (node->v.p[0]->nodetype == en_nacon
            && call_basename(node->v.p[0]->v.sp) != node->v.p[0]->v.sp) {
            scanexpr(node->v.p[1], 0);
            return;
        }
        scanexpr(node->v.p[0], 1);
        scanexpr(node->v.p[1], 0);
        break;

    case en_fnegs:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:

    case en_fnegd:
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:
    case en_d_ref:
    case en_f_ref:
    case en_m_ref:
        /*
         * A struct copy or float access to a local takes the slot's
         * address: voids a scalar member or union member at that offset.
         */
        scanexpr(node->v.p[0], 1);
        break;
    }
}

void
scan(struct snode *block)

/*
 * scan will gather all optimizable expressions into the expression list for
 * a block of statements.
 */
{
    int             w, away;
    long            f, fin, prob;

    fin = scan_freq;
    while (block != NULL) {
        switch (block->stype) {
        case st_asm:
            scan_call = 1;
            break;
        case st_return:
        case st_expr:
            opt4(&block->exp);
            scanexpr(block->exp, 0);
            break;
        case st_while:
        case st_do:
            w = scan_weight;
            f = scan_freq;
            if (scan_weight < 512)
                scan_weight *= 8;
            scan_freq = freq_loop(f);
            opt4(&block->exp);
            scanexpr(block->exp, 0);
            scan(block->s1);
            scan_weight = w;
            scan_freq = f;
            break;
        case st_for:
            opt4(&block->label);
            scanexpr((struct enode *)block->label, 0);
            w = scan_weight;
            f = scan_freq;
            if (scan_weight < 512)
                scan_weight *= 8;
            scan_freq = freq_loop(f);
            opt4(&block->exp);
            scanexpr(block->exp, 0);
            scan(block->s1);
            opt4(&block->s2);
            scanexpr((struct enode *)block->s2, 0);
            scan_weight = w;
            scan_freq = f;
            break;
        case st_if:
            opt4(&block->exp);
            scanexpr(block->exp, 0);
            f = scan_freq;
            prob = cond_prob(block->exp);
            /* leaving the loop or the function is the unlikely way */
            away = block_leaves(block->s1);
            if (away == 1 && prob > PROB_ONE / 8)
                prob = PROB_ONE / 8;
            scan_freq = freq_share(f, prob);
            scan(block->s1);
            scan_freq = freq_share(f, PROB_ONE - prob);
            scan(block->s2);
            /* what follows runs only when the if did not leave */
            scan_freq = away ? freq_share(f, PROB_ONE - prob) : f;
            break;
        case st_switch:
            opt4(&block->exp);
            scanexpr(block->exp, 0);
            f = scan_freq;
            scan_freq = freq_share(f, PROB_ONE / 4);
            scan(block->s1);
            scan_freq = f;
            break;
        case st_case:
            f = scan_freq;
            scan(block->s1);
            scan_freq = f;
            break;
        case st_label:
            /* reached by goto too: as often as the block is entered */
            scan_freq = fin;
            break;
        case st_goto:
        case st_break:
        case st_continue:
        case st_comment:
            break;
        }
        block = block->next;
    }
    scan_freq = fin;
}

void
exchange(struct cse **c1)

/*
 * exchange will exchange the order of two expression entries following c1 in
 * the linked list.
 */
{
    struct cse     *csp1, *csp2;

    csp1 = *c1;
    csp2 = csp1->next;
    csp1->next = csp2->next;
    csp2->next = csp1;
    *c1 = csp2;
}

/* what a register for csp saves, by how often it is used */
static long
hotness(csp)
    struct cse     *csp;
{
    if (desire(csp) == 0)
        return 0L;
    return lvalue(csp->exp) ? 2 * csp->freq : csp->freq;
}

int
desire(struct cse *csp)

/*
 * returns the desirability of optimization for a subexpression.
 */
{
    struct enode   *ep1;

    if (csp->voidf)
        return 0;

    ep1 = csp->exp;

    if (ep1->nodetype == en_icon && ep1->v.i < 16 && ep1->v.i >= 0)
        return (0);

    if (lvalue(csp->exp))
        return 2 * csp->uses;

    return csp->uses;
}

/* bytes of a local the expression reads, or 0 if it is no local scalar */
static int
local_ref_bytes(ep)
    struct enode   *ep;
{
    int             b;

    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_b_ref: case en_ub_ref:
        b = 1;
        break;
    case en_w_ref: case en_uw_ref:
        b = 2;
        break;
    case en_l_ref: case en_ul_ref:
        b = 4;
        break;
    default:
        return 0;
    }
    if (ep->v.p[0] == NULL || ep->v.p[0]->nodetype != en_autocon
        || ep->v.p[0]->v.i >= 0)
        return 0;
    return b;
}

/*
 * The locals given registers cover the frame (padding aside) and none
 * stays in memory: a size estimate only, codegen decides the frame.
 */
static int
frame_all_regs()
{
    struct cse     *csp;
    long            bytes;
    int             b;

    if (lc_auto <= 0)
        return 0;
    bytes = 0;
    for (csp = olist; csp != NULL; csp = csp->next) {
        b = local_ref_bytes(csp->exp);
        if (b == 0)
            continue;
        if (csp->reg == -1)
            return 0;
        bytes += b;
    }
    return bytes >= (long) lc_auto - 3;
}

int
bsort(struct cse **list)

/*
 * bsort implements a bubble sort on the expression list.
 */
{
    int             rc;
    struct cse     *csp1, *csp2;

    csp1 = *list;
    if (csp1 == NULL || csp1->next == NULL)
        return 0;
    rc = bsort(&(csp1->next));
    csp2 = csp1->next;
    if (hotness(csp1) < hotness(csp2)) {
        exchange(list);
        return 1;
    }
    return rc;
}

/*
 * Register parameters (__regargs, or an __asm function without a stub):
 * if ep is the frame lvalue of one of fn's register parameters, return
 * the register it arrives in (0-7 D0-D7, 8-14 A0-A6), else -1.  Func.c
 * gives those parameters negative frame slots.
 */
static int
ra_param_slot(fn, ep)
    SYM            *fn;
    struct enode   *ep;
{
    SYM            *sp;
    int             r;

    if (fn == NULL || fn->tp == NULL || ep == NULL || !lvalue(ep)
        || ep->v.p[0] == NULL || ep->v.p[0]->nodetype != en_autocon)
        return -1;
    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        r = fn_param_reg(fn, sp);
        if (r >= 0 && sp->value.i == ep->v.p[0]->v.i)
            return r;
    }
    return -1;
}

static struct amode *
ra_in_reg(r)
    int             r;
{
    if (r < 8)
        return makedreg((enum e_am) r);
    return makeareg((enum e_am) (r - 8));
}

/*
 * Entry code for a register-parameter function, emitted after the movem
 * save and before any preload (preloads use the D0/D1/A0/A1
 * temporaries): a parameter the allocator cached goes straight from its
 * argument register to that register; the others are stored to their
 * frame slot (what gen_regargs_spill does when not optimizing).  No
 * other candidate is given an argument register (ra_pick), so the
 * moves cannot overwrite an argument not yet read.
 */
static void
ra_entry_moves(fn)
    SYM            *fn;
{
    SYM            *sp;
    struct cse     *csp;
    int             r;

    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        r = fn_param_reg(fn, sp);
        if (r < 0)
            continue;
        for (csp = olist; csp != NULL; csp = csp->next)
            if (csp->reg != -1 && ra_param_slot(fn, csp->exp) == r)
                break;
        if (csp != NULL) {
            if (csp->reg != r)
                gen_code(op_move, 4, ra_in_reg(r), ra_in_reg(csp->reg));
        }
        else
            gen_code(op_move, 4, ra_in_reg(r),
                     make_frame_ref((long) ra_slot_base(sp)));
    }
}

extern int      inl_slot_expr();

/*
 * Can csp have register reg?  An ordinary candidate needs it to itself.
 * An inliner temporary (inl_expr != 0) lives only inside one top-level
 * expression, so it may share reg with temporaries of other expressions.
 */
static long     ra_in_mask;     /* argument registers of ra_fn */
static SYM     *ra_fn_cur;

static int
ra_reg_ok(csp, reg)
    struct cse     *csp;
    int             reg;
{
    struct cse     *o;

    /* an argument register belongs to its own parameter until read */
    if ((ra_in_mask >> reg) & 1L)
        if (ra_param_slot(ra_fn_cur, csp->exp) != reg)
            return 0;

    for (o = olist; o != NULL; o = o->next) {
        if (o == csp || o->reg != reg)
            continue;
        if (csp->inl_expr == 0 || o->inl_expr == 0
            || o->inl_expr == csp->inl_expr)
            return 0;
    }
    return 1;
}

/*
 * A char or short variable needs a data register: move.b has no address
 * register form, and move.w to one sign-extends.
 */
static int
ra_narrow(ep)
    struct enode   *ep;
{
    return ep->nodetype == en_b_ref || ep->nodetype == en_ub_ref
        || ep->nodetype == en_w_ref || ep->nodetype == en_uw_ref;
}

/* the first register of lo..hi (and A6 if a6) that csp may have, or -1 */
static int
ra_pick(csp, lo, hi, a6)
    struct cse     *csp;
    int             lo, hi, a6;
{
    int             r;

    for (r = lo; r <= hi; r++)
        if (ra_reg_ok(csp, r))
            return r;
    /*
     * A4 where it is no data base and no callee could want it: -data=far
     * functions that call nothing.
     */
    if (hi == 11 && !scan_call && !OPT_REF(OPT_OFF_DataNear)
        && ra_reg_ok(csp, 12))
        return 12;
    /* A5 when the frame is addressed from A7 (GenStmt frame_pseudo) */
    if (hi == 11 && frame_pseudo && ra_reg_ok(csp, 13))
        return 13;
    if (a6 && ra_reg_ok(csp, 14))
        return 14;
    return -1;
}

/*
 * csp needs a data register and they are taken: free one by moving a
 * variable that is only copied, added or compared to an address register.
 */
static int
ra_make_room(csp, a6)
    struct cse     *csp;
    int             a6;
{
    struct cse     *o, *best;
    int             r, d;

    best = NULL;
    for (o = olist; o != NULL; o = o->next)
        if (o != csp && o->reg >= 2 && o->reg <= 7 && o->needd == 0L
            && !o->dataop && o->inl_expr == 0
            && (o->exp->nodetype == en_l_ref || o->exp->nodetype == en_ul_ref)
            && ra_param_slot(ra_fn_cur, o->exp) != o->reg)
            best = o;       /* the last is the least used */
    if (best == NULL)
        return -1;
    r = ra_pick(best, 10, 11, a6);
    if (r < 0)
        return -1;
    d = best->reg;
    best->reg = r;
    if (ra_reg_ok(csp, d))
        return d;
    best->reg = d;          /* shared with inliner temporaries */
    return -1;
}

/*
 * A local slot referenced as two types (a union, a struct whose first
 * member is also copied whole) or as a bitfield cannot live in one
 * register: void every candidate at that offset.
 */
static void
ra_void_aliases(void)
{
    struct cse     *a, *b;
    struct enode   *ea, *eb;

    for (a = olist; a != NULL; a = a->next) {
        ea = a->exp;
        if (!lvalue(ea) || ea->v.p[0] == NULL
            || ea->v.p[0]->nodetype != en_autocon)
            continue;
        if (ea->size > 255) {
            a->voidf = TRUE;
            continue;
        }
        for (b = olist; b != NULL; b = b->next) {
            eb = b->exp;
            if (b == a || !lvalue(eb) || eb->v.p[0] == NULL
                || eb->v.p[0]->nodetype != en_autocon
                || eb->v.p[0]->v.i != ea->v.p[0]->v.i)
                continue;
            if (eb->nodetype != ea->nodetype || eb->size != ea->size) {
                a->voidf = TRUE;
                b->voidf = TRUE;
            }
        }
    }
}

void
allocate(void)

/*
 * allocate will allocate registers for the expressions that have a high
 * enough desirability.
 */
{
    struct cse     *csp;
    struct enode   *exptr;
    int             mask, a6_free;
    struct amode   *ap, *ap2;
    SYM            *ra_fn;

    ra_fn = (lastfunc != NULL && fn_has_regparms(lastfunc)) ? lastfunc : NULL;
    ra_fn_cur = ra_fn;
    ra_in_mask = fn_param_mask(ra_fn);
    /*
     * Registers: D2-D7 (D2 is callee-saved under the Amiga ABI like
     * D3-D7; the temporaries are D0/D1 only), A2/A3 and A6 (ra_pick).
     * A4 is the Amiga/cclib near-data base (LinkerDB); CSE must not
     * clobber it or argv/path strings turn to garbage at runtime (seen as
     * "can't open input ahafadaba...").  A5 is the frame pointer.
     */
    a6_free = Options.Frame != 6;
    mask = 0;
    ra_void_aliases();
    for (csp = olist; csp != NULL; csp = csp->next) {
        csp->reg = -1;
        csp->inl_expr = 0;
        if (csp->exp->nodetype == en_l_ref || csp->exp->nodetype == en_ul_ref)
            if (csp->exp->v.p[0] != NULL
                && csp->exp->v.p[0]->nodetype == en_autocon
                && csp->exp->v.p[0]->v.i < 0)
                csp->inl_expr = inl_slot_expr(csp->exp->v.p[0]->v.i);
    }
    while (bsort(&olist));  /* sort the expression list */
    for (csp = olist; csp != NULL; csp = csp->next) {
        int             isparam;

        /*
         * Stack parameters (positive 8(A5)/12(A5)) are register candidates
         * like locals and are loaded once at entry.  (They were kept in
         * memory after argc came back as NBENCHES; the cause was
         * temporaries freed out of order around a register operand, e.g.
         * gen_xbin, and in-place extends of register variables.)
         */
        isparam = 0;
        /*
         * Do not CSE en_nacon into A2/A3.  That became `lea _printf,A2`
         * / `jsr (A2)` (and &_bench_dbg).  cclib printf smashes A2; the
         * next jsr (A2) hangs after the header line.
         */
        /*
         * A char/short register parameter is moved whole into its
         * register, which keeps the width (repexpr), like a long one.
         */
        if (desire(csp) >= 3 && !isparam
            && csp->exp->nodetype != en_nacon) {
            /*
             * Pointers (duses > 0) -> A2/A3.
             * Lvalue contents -> D-regs.
             * Symbol addresses stay unallocated (reload the label).
             * Integer constants are never put in A-regs.
             */
            /*
             * A6 too: library calls movem A2-A6 round the jsr
             * (Builtins.c gen_pragma_lvo), so a register variable there
             * survives LVO calls.  Not when A6 is the frame.
             */
            int             pr, a6_ok;

            /*
             * A6 in a function with #pragma library calls is saved and
             * restored round each call (4 bytes): worth it only for a
             * value used more than twice as often as the calls.
             */
            a6_ok = a6_free
                && csp->uses + csp->duses > 2 * scan_libcall;
            /* a parameter in D2-D7/A2/A3/A6 stays where it arrives */
            pr = ra_fn != NULL ? ra_param_slot(ra_fn, csp->exp) : -1;
            if (((pr >= 2 && pr <= 7 && lvalue(csp->exp))
                 || ((pr == 10 || pr == 11 || (pr == 14 && a6_ok))
                     && !ra_narrow(csp->exp)))
                && ra_reg_ok(csp, pr))
                csp->reg = pr;
            if (csp->reg == -1 && csp->duses > 0 && !ra_narrow(csp->exp))
                csp->reg = ra_pick(csp, 10, 11, a6_ok);
            if (csp->reg == -1 && lvalue(csp->exp))
                csp->reg = ra_pick(csp, 2, 7, 0);
            if (csp->reg == -1 && lvalue(csp->exp)
                && (csp->needd > 0L || csp->dataop
                    || ra_narrow(csp->exp)))
                csp->reg = ra_make_room(csp, a6_ok);
            if (csp->reg == -1 && csp->duses == 0 && lvalue(csp->exp)
                && !csp->dataop
                && (csp->exp->nodetype == en_l_ref
                    || csp->exp->nodetype == en_ul_ref)) {
                /*
                 * D2-D7 taken: a long that is only moved, added, compared
                 * or read (loop bounds, offsets) does well in A2/A3/A6.
                 * Codegen copies it to a data register for anything else.
                 */
                csp->reg = ra_pick(csp, 10, 11, a6_ok);
            }
            /* else leave csp->reg == -1 */
        }
        if (csp->reg != -1)
            mask = mask | (1 << csp->reg);
    }

    /*
     * Size: a register costs a load (stack parameters and computed
     * values) and its share of the movem save/restore (8 bytes for the
     * first), and saves about 2 bytes a use against d16(A5).  Outside
     * loops (uses < 8: scan_weight is 8 per loop level), a parameter or
     * value used once or twice stays in memory, and if what is left
     * saves less than the movem costs, nothing gets a register.
     * SAS/C ht_wire_to_status(rc): no movem of D2 for two reads of rc.
     */
    {
        int             hot, benefit, load;

        hot = 0;
        benefit = 0;
        for (csp = olist; csp != NULL; csp = csp->next) {
            if (csp->reg == -1)
                continue;
            if (csp->uses >= 8 || (ra_fn != NULL
                                   && ra_param_slot(ra_fn, csp->exp) >= 0)) {
                hot = 1;
                continue;
            }
            load = !lvalue(csp->exp)
                || (csp->exp->v.p[0] != NULL
                    && csp->exp->v.p[0]->nodetype == en_autocon
                    && csp->exp->v.p[0]->v.i > 0);
            /* a pointer left in memory is reloaded into An at each use */
            if (load && csp->uses <= 2 && csp->duses == 0) {
                csp->reg = -1;
                continue;
            }
            benefit += 2 * csp->uses + 2 * csp->duses - (load ? 4 : 0);
        }
        /*
         * If the chosen registers hold every local, the frame goes
         * (link/unlk, 6 bytes; PeepGen drops an unused frame).
         */
        if (!hot && benefit > 0 && benefit < 8 && frame_all_regs())
            benefit += 6;
        if (!hot && benefit < 8)
            for (csp = olist; csp != NULL; csp = csp->next)
                csp->reg = -1;
        mask = 0;
        for (csp = olist; csp != NULL; csp = csp->next)
            if (csp->reg != -1)
                mask |= 1 << csp->reg;
    }

    /*
     * A function that makes #pragma library calls saves A6 here once
     * (free when there is a movem already) instead of round every call.
     */
    if (scan_libcall && !(mask & (1 << 14)) && Options.Frame != 6) {
        mask |= 1 << 14;
        lvo_a6_saved = 1;
    }
    if (fn_saveds_near())
        mask |= 1 << 12;    /* -data=near __saveds: A4 = _LinkerDB */
    if (mask != 0)
        gen_code(op_movem, 4, make_mask(mask), push);
    if (fn_saveds_near())
        gen_load_a4();

    save_mask = mask;

    if (ra_fn != NULL)
        ra_entry_moves(ra_fn);

    for (csp = olist; csp != NULL; csp = csp->next) {
        if (csp->reg != -1) {   /* see if preload needed */
            exptr = csp->exp;
            if (ra_fn != NULL && ra_param_slot(ra_fn, exptr) >= 0)
                continue;       /* loaded by ra_entry_moves */
            if (!lvalue(exptr) || (exptr->v.p[0]->v.i > 0)) {
                initstack();
                ap = gen_expr(exptr, F_ALL, 4);
                if (csp->reg < 8) {
                    ap2 = makedreg((enum e_am) (csp->reg));
                    if (ap->mode == am_immed)
                        make_legal(ap, F_AREG, 4);
                    gen_code(op_move, 4, ap, ap2);
                }
                else {
                    ap2 = makeareg((enum e_am) (csp->reg - 8));
                    gen_code(op_move, 4, ap, ap2);
                }
                freeop(ap);
            }
        }
    }
}

void
repexpr(struct enode *node)

/*
 * repexpr will replace all allocated references within an expression with
 * tempref nodes.
 */
{
    struct cse     *csp;

    if (node == NULL)
        return;
    switch (node->nodetype) {
    case en_icon:
    case en_nacon:
    case en_labcon:
    case en_autocon:
        if ((csp = searchnode(node)) != NULL)
            if (csp->reg > 0) {
                node->nodetype = en_tempref;
                node->v.i = csp->reg;
            }
        break;
    case en_b_ref:
    case en_ub_ref:
    case en_w_ref:
    case en_uw_ref:
    case en_l_ref:
    case en_ul_ref:
    case en_m_ref:
    case en_f_ref:
    case en_d_ref:
        if ((csp = searchnode(node)) != NULL) {
            if (csp->reg > 0) {
                /*
                 * Keep a char/short variable's width: codegen stores it
                 * with move.b/.w and extends it for wider reads.
                 */
                switch (node->nodetype) {
                case en_b_ref:
                    node->size = 1;
                    node->signedflag = 1;
                    break;
                case en_ub_ref:
                    node->size = 1;
                    node->signedflag = 0;
                    break;
                case en_w_ref:
                    node->size = 2;
                    node->signedflag = 1;
                    break;
                case en_uw_ref:
                    node->size = 2;
                    node->signedflag = 0;
                    break;
                default:
                    break;
                }
                node->nodetype = en_tempref;
                node->v.i = csp->reg;
            }
            else
                repexpr(node->v.p[0]);
        }
        else
            repexpr(node->v.p[0]);
        break;

    case en_ll_ref:
    case en_ull_ref:
        /* Keep as memory operand; do not replace with tempref. */
        repexpr(node->v.p[0]);
        break;

    case en_cbl:
    case en_cbw:
    case en_cwl:
    case en_clf:
    case en_cld:
    case en_cfd:
    case en_cfl:
    case en_cdl:
    case en_cdf:

    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
    case en_llcl:
    case en_llcul:

    case en_uminus:
    case en_not:
    case en_compl:
    case en_info:
        repexpr(node->v.p[0]);
        break;

    case en_ainc:
    case en_adec:
    case en_faincs:
    case en_fadecs:
    case en_faincd:
    case en_fadecd:
        repexpr(node->v.p[0]);
        repexpr(node->v.p[1]);
        break;

    case en_fnegs:
    case en_fnegd:
        repexpr(node->v.p[0]);
        break;

    /* 64-bit arithmetic: operands may hold CSE'd 32-bit subexpressions. */
    case en_lladd:
    case en_ulladd:
    case en_llsub:
    case en_ullsub:
    case en_llmul:
    case en_ullmul:
    case en_lldiv:
    case en_ulldiv:
    case en_llmod:
    case en_ullmod:
    case en_add:
    case en_sub:
    case en_mul:
    case en_umul:
    case en_div:
    case en_udiv:
    case en_mod:
    case en_umod:
    case en_lsh:
    case en_rsh:
    case en_and:
    case en_or:
    case en_xor:
    case en_land:
    case en_lor:
    case en_eq:
    case en_ne:
    case en_lt:
    case en_ult:
    case en_le:
    case en_ule:
    case en_gt:
    case en_ugt:
    case en_ge:
    case en_uge:
    case en_cond:
    case en_void:
    case en_asadd:
    case en_assub:
    case en_asmul:
    case en_asdiv:
    case en_asmod:
    case en_asumul:
    case en_asudiv:
    case en_asumod:
    case en_asor:
    case en_asand:
    case en_aslsh:
    case en_asrsh:
    case en_aseor:
    case en_fcall:
    case en_assign:

    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:

    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:

        repexpr(node->v.p[0]);
        repexpr(node->v.p[1]);
        break;
    }
}

void
repcse(struct snode *block)

/*
 * repcse will scan through a block of statements replacing the optimized
 * expressions with their temporary references.
 */
{
    while (block != NULL) {
        switch (block->stype) {
        case st_stabn:
        case st_stabs:
            repexpr(block->exp);
            break;
        case st_return:
        case st_expr:
            repexpr(block->exp);
            break;
        case st_while:
        case st_do:
            repexpr(block->exp);
            repcse(block->s1);
            break;
        case st_for:
            repexpr((struct enode *)block->label);
            repexpr(block->exp);
            repcse(block->s1);
            repexpr((struct enode *)block->s2);
            break;
        case st_if:
            repexpr(block->exp);
            repcse(block->s1);
            repcse(block->s2);
            break;
        case st_switch:
            repexpr(block->exp);
            repcse(block->s1);
            break;
        case st_case:
            repcse(block->s1);
            break;
        case st_goto:
        case st_label:
        case st_break:
        case st_continue:
        case st_comment:
            break;
        }
        block = block->next;
    }
}

void
opt1(struct snode *block)

/*
 * opt1 is the externally callable optimization routine. it will collect and
 * allocate common subexpressions and substitute the tempref for all
 * occurrances of the expression within the block.
 * 
 */
{
    lvo_a6_saved = 0;
    scan_libcall = 0;
    scan_call = 0;
    scan_freq = FREQ_ONE;
    if (Options.Optimize) {
        olist = NULL;
        scan(block);    /* collect expressions */
        allocate(); /* allocate registers */
        repcse(block);  /* replace allocated expressions */
    }
}
