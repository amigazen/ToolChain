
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
 * $Log:	GenFloat.c,v $
 * Revision 3.33  90/04/05  22:33:46  lionel
 * Changed library function callouts to prevent collisions with user functions
 * 
 * Revision 3.32  90/02/03  16:24:13  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * GenFloat.c
 * 
 * This module contains all of the code generation routines for evaluating
 * floating-point expressions and conditions.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

struct amode   *temp_data(), *temp_addr(), *makeareg(), *makedreg();
struct amode   *copy_addr(), *temp_float();
struct amode   *make_autocon(), *make_delta(), *make_immed();
struct enode   *makenode();

struct amode   *request_addr(), *request_data(), *request_float();
struct amode   *request_reg();

struct amode   *gen_expr(); /* forward declaration */
void            swap_nodes();   /* ditto */

extern int      avail_data(), avail_addr();
extern struct amode *check_float();
extern void     flush_regs();

extern struct amode push[], pop[];

/*
 * Soft-float routines leave the double result in D0:D1.  Parking that
 * pair in a fresh frame slot (and returning a memory amode) avoids
 * temp_float(): allocating an freg after FD* often gen_push-es a stale
 * D0 as sr_data - seen as move.l D0,-(A7) in getfrac, which locked the
 * Amiga when ac-self compiled a file containing 1.0.
 */
/*
 * Soft-float D0:D1 -> fresh frame slot.  Also used by make_legal(F_FREG)
 * so integer->double conversions do not share one float_auto cell.
 */
struct amode   *
float_result_mem()
{
    struct amode   *mem, *dst;

    lc_auto += 8;
    mem = make_autocon(-lc_auto);
    dst = copy_addr(mem);
    gen_code(op_move, 4, makedreg((enum e_am) 0), dst);
    dst = make_delta(dst, 4);
    gen_code(op_move, 4, makedreg((enum e_am) 1), dst);
    mem->tempflag = 1;
    return mem;
}

struct amode   *
gen_stabn(node, flags, size)

/*
 * Generate the code for a op_stabn instruction
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_stabn.\n" );
#endif
        return NULL;
    }

    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);
    ap2 = gen_expr(node->v.p[1], flags, size);
    make_legal(ap2, flags, size);

    return ap1;
}


struct amode   *
gen_stabs(node, flags, size)

/*
 * Generate the code for a op_stabs instruction
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_stabn.\n" );
#endif
        return NULL;
    }

    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);
    ap2 = gen_expr(node->v.p[1], flags, size);
    make_legal(ap2, flags, size);

    return ap1;
}

extern void     gen_ieee_call();     /* Builtins.c */
extern char    *xalloc();

/*
 * -math=68881: FPU instructions instead of the soft-float calls.
 *
 * Values keep the soft-float homes: a double result is a fresh frame
 * slot (as float_result_mem), a float result a data register.  Each
 * operation loads FP0, works on it and stores it, so only FP0 is used
 * and nothing is kept in FPU registers between operations (no FPU
 * registers to save; FP0/FP1 are scratch under every Amiga ABI).
 * Doubles move as .d (never .x: the 68080 stores .x differently).
 * Returns still use D0:D1 / D0, so FPU code links with soft-float code.
 */
int             fpu_strict;         /* -fpstrict: no excess precision */
int             fpu_cmp_pending;    /* gen_compare left an fcmp: FBcc next */

int
fpu_on()
{
    return OPT_REF(OPT_OFF_MathCall) == MATH_68881;
}

static struct amode *
fp_reg(n)
    int             n;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_fpreg;
    ap->preg = (enum e_am) n;
    return ap;
}

/* a double operand as a memory EA (D0:D1 results go to a fresh slot) */
static struct amode *
fpu_dsrc(node)
    struct enode   *node;
{
    struct amode   *ap;
    int             fl;

    fl = node->nodetype == en_d_ref ? (F_MEM | F_IMMED) : (F_FREG | F_MEM);
    ap = gen_expr(node, fl, 8);
    make_legal(ap, fl, 8);
    if (ap != NULL && ap->mode == am_freg) {
        validate(ap);
        freeop(ap);
        ap = float_result_mem();
    }
    return ap;
}

/* a float operand: data register or memory */
static struct amode *
fpu_ssrc(node)
    struct enode   *node;
{
    struct amode   *ap;

    ap = gen_expr(node, F_DREG | F_MEM, 4);
    make_legal(ap, F_DREG | F_MEM, 4);
    return ap;
}

/* FP0 -> a fresh 8-byte frame slot (the double result) */
struct amode   *
fpu_dresult()
{
    struct amode   *mem;
    struct amode   *dst;

    lc_auto += 8;
    mem = make_autocon(-lc_auto);
    /*
     * tempflag 2 on the store's own operand: a fresh slot its one
     * consumer reads once, so peep_fpu_slots may drop the store when it
     * folds that read (reload into FP0, or the two pushes of an argument).
     */
    dst = copy_addr(mem);
    dst->tempflag = 2;
    gen_code(op_fpmove, FP_D, fp_reg(0), dst);
    mem->tempflag = 1;
    return mem;
}

/* FP0 -> a data register temporary (the float result) */
static struct amode *
fpu_sresult()
{
    struct amode   *ap;

    ap = temp_data();
    gen_code(op_fpmove, FP_S, fp_reg(0), ap);
    return ap;
}

/* the FPU op for a soft-float binary op */
static enum e_op
fpu_binop(op)
    enum e_op       op;
{
    switch (op) {
    case op_fadd: return op_fpadd;
    case op_fsub: return op_fpsub;
    case op_fmul: return op_fpmul;
    case op_fdiv: return op_fpdiv;
    case op_cmp:  return op_fpcmp;
    default:      return op_nop;    /* fmod: keep the library call */
    }
}

/*
 * left OP right for doubles (sz FP_D) or floats (FP_S).  op_cmp leaves
 * the FPU condition codes for the FBcc gen_compare's caller emits.
 */
static struct amode *
fpu_binary(node, sz, op)
    struct enode   *node;
    int             sz;
    enum e_op       op;
{
    struct amode   *ap1, *ap2;
    enum e_op       fop;

    fop = fpu_binop(op);
    if (sz == FP_D) {
        ap2 = fpu_dsrc(node->v.p[1]);   /* right first, as soft-float */
        ap1 = fpu_dsrc(node->v.p[0]);
    }
    else {
        ap1 = fpu_ssrc(node->v.p[0]);
        ap2 = fpu_ssrc(node->v.p[1]);
    }
    if (ap1 == NULL || ap2 == NULL)
        return NULL;
    validate(ap2);
    validate(ap1);
    gen_code(op_fpmove, sz, ap1, fp_reg(0));
    gen_code(fop, sz, ap2, fp_reg(0));
    freeop(ap2);
    freeop(ap1);
    if (op == op_cmp) {
        fpu_cmp_pending = 1;
        return make_immed(0L);
    }
    return sz == FP_D ? fpu_dresult() : fpu_sresult();
}

/* gen_compare: fcmp for a float (FP_S) or double (FP_D) comparison */
void
fpu_compare(node, sz)
    struct enode   *node;
    int             sz;
{
    (void) fpu_binary(node, sz, op_cmp);
}

/* the FBcc / FScc for an integer Bcc / Scc after an fcmp */
enum e_op
fpu_cond_op(op, negated)
    enum e_op       op;
    int             negated;
{
    /*
     * C comparisons are false when either side is a NaN, so their
     * negations are true: ordered predicates for the comparison and
     * "unordered or" ones for its negation.  == and != need neither.
     */
    switch (op) {
    case op_beq: return op_fbeq;
    case op_bne: return op_fbne;
    /* negated: falsejp's inverse branch (bge for <, so "not <") */
    case op_bgt: return negated ? op_fbugt : op_fbogt;
    case op_bge: return negated ? op_fbuge : op_fboge;
    case op_blt: return negated ? op_fbult : op_fbolt;
    case op_ble: return negated ? op_fbule : op_fbole;
    case op_seq: return op_fseq;
    case op_sne: return op_fsne;
    case op_sgt: return op_fsogt;
    case op_sge: return op_fsoge;
    case op_slt: return op_fsolt;
    case op_sle: return op_fsole;
    default:     return op;
    }
}

/* conversions: en_cld en_cfd en_clf en_cfl en_cdl en_cdf */
static struct amode *
fpu_convert(node)
    struct enode   *node;
{
    struct amode   *ap, *ap2;
    int             from, to;

    switch (node->nodetype) {
    case en_cld: from = FP_L; to = FP_D; break;
    case en_cfd: from = FP_S; to = FP_D; break;
    case en_clf: from = FP_L; to = FP_S; break;
    case en_cfl: from = FP_S; to = FP_L; break;
    case en_cdl: from = FP_D; to = FP_L; break;
    case en_cdf: from = FP_D; to = FP_S; break;
    default:     return NULL;
    }
    if (from == FP_D)
        ap = fpu_dsrc(node->v.p[0]);
    else {
        ap = gen_expr(node->v.p[0], F_DREG | F_MEM, 4);
        make_legal(ap, F_DREG | F_MEM, 4);
    }
    if (ap == NULL)
        return NULL;
    validate(ap);
    /* to integer: C truncates toward zero, FMOVE.L would round */
    gen_code(to == FP_L ? op_fpintrz : op_fpmove, from, ap, fp_reg(0));
    freeop(ap);
    if (to == FP_D)
        return fpu_dresult();
    ap2 = temp_data();
    gen_code(op_fpmove, to, fp_reg(0), ap2);
    return ap2;
}

/* -x */
static struct amode *
fpu_neg(node, sz)
    struct enode   *node;
    int             sz;
{
    struct amode   *ap;

    ap = sz == FP_D ? fpu_dsrc(node->v.p[0]) : fpu_ssrc(node->v.p[0]);
    if (ap == NULL)
        return NULL;
    validate(ap);
    gen_code(op_fpneg, sz, ap, fp_reg(0));
    freeop(ap);
    return sz == FP_D ? fpu_dresult() : fpu_sresult();
}

/*
 * x++ / x-- (postfix: returns the old value).  The new value goes back
 * through the lvalue; the old one is kept in a slot (double) or a data
 * register (float).
 */
static struct amode *
fpu_aincdec(node, sz, op)
    struct enode   *node;
    int             sz;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *old;
    int             fl;

    fl = sz == FP_D ? (F_MEM | F_IMMED) : (F_DREG | F_IMMED);
    ap2 = gen_expr(node->v.p[1], fl, sz == FP_D ? 8 : 4);
    make_legal(ap2, fl, sz == FP_D ? 8 : 4);
    if (sz == FP_D && ap2 != NULL && ap2->mode == am_freg) {
        validate(ap2);
        freeop(ap2);
        ap2 = float_result_mem();
    }
    ap1 = gen_expr(node->v.p[0], F_MEM, sz == FP_D ? 8 : 4);
    make_legal(ap1, F_MEM, sz == FP_D ? 8 : 4);
    if (ap1 == NULL || ap2 == NULL)
        return NULL;
    validate(ap1);
    validate(ap2);
    gen_code(op_fpmove, sz, ap1, fp_reg(0));
    if (sz == FP_D)
        old = fpu_dresult();
    else {
        old = temp_data();
        gen_code(op_move, 4, ap1, old);
    }
    gen_code(op == op_fsub ? op_fpsub : op_fpadd, sz, ap2, fp_reg(0));
    gen_code(op_fpmove, sz, fp_reg(0), ap1);
    freeop(ap2);
    freeop(ap1);
    return old;
}


struct amode   *
gen_fsconvert(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3;
    if (fpu_on())
        return fpu_convert(node);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    flags = F_DREG;
    size = 4;

    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);

    validate(ap1);
    if ((int) ap1->preg != 0) {
        ap2 = request_data(0);
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 0));
        freeop(ap2);
    }
    freeop(ap1);

    /* the call changes D0/D1/A0/A1: a live temporary there is pushed */
    ap3 = request_data(1);
    freeop(ap3);
    ap3 = request_addr(0);
    freeop(ap3);
    ap3 = request_addr(1);
    freeop(ap3);

    switch (node->nodetype) {
    case en_cld:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".Fl2d", "MathIeeeDoubBasBase", 36, IEEE_REG);
        break;
    case en_cfd:
        PdcFlags |= PDC_IEEEDOUBLE | PDC_IEEESINGLE;
        call_library(".Fs2d");
        break;
    case en_clf:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".Fl2s", "MathIeeeSingBasBase", 36, IEEE_REG);
        ap2 = temp_data();
        if ((int)ap2->preg != 0)
            gen_code( op_move, 4, makedreg(0), ap2 );
        return (ap2);
    case en_cfl:
        /*
         * float->long: always the helper, which truncates in integer code;
         * IEEESPFix follows the FPU mode, which the math libraries change.
         */
        PdcFlags |= PDC_IEEESINGLE;
        call_library(".Fs2l");
        ap2 = temp_data();
        if ((int)ap2->preg != 0)
            gen_code( op_move, 4, makedreg(0), ap2 );
        return (ap2);

    }

    /* Fl2d / Fs2d -> D0:D1; park in memory (see float_result_mem). */
    return float_result_mem();
}

struct amode   *
gen_fconvert(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *apt;
    if (fpu_on())
        return fpu_convert(node);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    /*
     * Soft-float .Fd2s / .Fd2l want the double in D0:D1.  Do not use
     * make_legal(F_FREG): that path calls temp_float() after loading
     * D0:D1 and can push/clobber the pair (seen as a hang on 1.0f when
     * Expr used en_cdf).  Load from memory like gen_fbinary's left op.
     */
    size = 8;
    flags = F_MEM | F_IMMED;

    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);
    if (ap1 != NULL && ap1->mode == am_freg)
        ap1 = check_float(ap1);

    if (ap1 == NULL)
        return NULL;

    validate(ap1);
    load_pair(ap1);
    freeop(ap1);

    switch (node->nodetype) {
    case en_cdl:
        PdcFlags |= PDC_IEEEDOUBLE;
        call_library(".Fd2l");     /* integer code, as .Fs2l above */
        break;
    case en_cdf:
        PdcFlags |= PDC_IEEEDOUBLE | PDC_IEEESINGLE;
        call_library(".Fd2s");
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded floating convert\n" );
#endif
        break;
    }

    ap2 = temp_data();
    if ((int) ap2->preg != 0)
        gen_code(op_move, 4, makedreg((enum e_am) 0), ap2);

    return (ap2);
}

struct amode   *
gen_fsunary(node, flags, size, op)

/*
 * generate code to evaluate a unary minus or complement.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap, *ap2;
    if (fpu_on() && node != NULL && op == op_fneg)
        return fpu_neg(node, FP_S);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_fsunary.\n" );
#endif
        return NULL;
    }

    flags = F_DREG;
    ap = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap, flags, size);

    if ((int) ap->preg != 0) {
        ap2 = request_data(0);
        gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
        freeop(ap2);
    }
    freeop(ap);

    switch (op) {
    case op_fneg:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSneg", "MathIeeeSingBasBase", 60, IEEE_REG);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded unary float operation\n" );
#endif
        break;
    }

    ap = temp_data();
    if ((int) ap->preg != 0)
        gen_code(op_move, 4, makedreg((enum e_am) 0), ap);

    return ap;
}

struct amode   *
gen_funary(node, flags, size, op)

/*
 * generate code to evaluate a unary minus or complement.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap;
    if (fpu_on() && node != NULL && op == op_fneg)
        return fpu_neg(node, FP_D);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_funary.\n" );
#endif
        return NULL;
    }

    flags = F_FREG;

    ap = gen_expr(node->v.p[0], flags, size);
    make_legal(ap, flags, size);

    /* Ensure operand is in D0:D1 for .FDneg. */
    if (ap->mode != am_freg || (int) ap->preg != 0) {
        if (ap->mode == am_freg)
            ap = check_float(ap);
        validate(ap);
        load_pair(ap);
    }
    else
        validate(ap);
    freeop(ap);

    switch (op) {
    case op_fneg:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDneg", "MathIeeeDoubBasBase", 60, IEEE_REG);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded unary float operation\n" );
#endif
        break;
    }

    return float_result_mem();
}

struct amode   *
gen_fsbinary(node, flags, size, op)

/*
 * generate code to evaluate a binary node and return the addressing mode of
 * the result.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    if (fpu_on() && node != NULL && fpu_binop(op) != op_nop)
        return fpu_binary(node, FP_S, op);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_fsbinary.\n" );
#endif
        return NULL;
    }

    flags = F_DREG;

    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);
    ap2 = gen_expr(node->v.p[1], flags, size);
    make_legal(ap2, flags, size);

    validate(ap2);
    validate(ap1);

    if (op == op_fadd || op == op_fmul) {
        if ((int) ap1->preg == 0) {
            if ((int) ap2->preg != 1) {
                ap3 = request_data(1);
                gen_code(op_move, 4, ap2, ap3);
                freeop(ap3);
            }
        }
        else if ((int) ap1->preg == 1) {
            if ((int) ap2->preg != 0) {
                ap3 = request_data(0);
                gen_code(op_move, 4, ap2, ap3);
                freeop(ap3);
            }
        }
        else {
            if ((int) ap2->preg == 0) {
                ap3 = request_data(1);
                gen_code(op_move, 4, ap1, ap3);
                freeop(ap3);
            }
            else if ((int) ap2->preg == 1) {
                ap3 = request_data(0);
                gen_code(op_move, 4, ap1, ap3);
                freeop(ap3);
            }
        }
    }
    else {
        if ((int) ap1->preg == 0) {
            if ((int) ap2->preg != 1) {
                ap3 = request_data(1);
                gen_code(op_move, 4, ap2, ap3);
                freeop(ap3);
            }
        }
        else if ((int) ap2->preg == 1) {
            ap3 = request_data(0);
            gen_code(op_move, 4, ap1, ap3);
            freeop(ap3);
        }
        else {
            if ((int) ap1->preg == 1) {
                if ((int) ap2->preg == 0)
                    gen_code(op_exg, 4, ap1, ap2);
                else {
                    ap3 = request_data(0);
                    gen_code(op_move, 4, ap1, ap3);
                    gen_code(op_move, 4, ap2, ap1);
                    freeop(ap3);
                }
            }
            else if ((int) ap2->preg == 0) {
                ap3 = request_data(1);
                gen_code(op_move, 4, ap2, ap3);
                gen_code(op_move, 4, ap1, ap2);
                freeop(ap3);
            }
        }
    }

    freeop(ap2);
    freeop(ap1);

    switch (op) {
    case op_fadd:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSadd", "MathIeeeSingBasBase", 66, IEEE_REG);
        break;
    case op_fsub:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSsub", "MathIeeeSingBasBase", 72, IEEE_REG);
        break;
    case op_fmul:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSmul", "MathIeeeSingBasBase", 78, IEEE_REG);
        break;
    case op_fdiv:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSdiv", "MathIeeeSingBasBase", 84, IEEE_REG);
        break;
    case op_fmod:
        PdcFlags |= PDC_IEEESINGLE;
        call_library(".FSmod");
        break;
    case op_cmp:
        /* D0 = -1/0/1 (left vs right), 2 unordered; gen_compare tests it */
        PdcFlags |= PDC_IEEESINGLE;
        call_library(".FScmp");     /* checks for NaN first */
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded binary floating operation\n" );
#endif
        break;
    }

    /* a compare leaves -1/0/1/2 in D0 for gen_compare: nothing to keep */
    if (op == op_cmp)
        return make_immed(0L);

    ap1 = temp_data();

    if ((int) ap1->preg != 0)
        gen_code(op_move, size, makedreg((enum e_am) 0), ap1);

    return ap1;
}

struct amode   *
gen_fbinary(node, flags, size, op)

/*
 * generate code to evaluate a binary node and return the addressing mode of
 * the result.
 *
 * Amiga soft-float ABI: left in D0:D1, right addressed by A0, result in D0:D1.
 * Always park the right-hand double in a frame temp and load the left into
 * D0:D1 - the old freg/push shuffle left unbalanced -(A7) in getfrac
 * (gen-1 partially recovered; gen-2 leaked 8-12 bytes per digit).
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    int             used;
    struct amode   *ap1, *ap2, *apt;
    if (fpu_on() && node != NULL && fpu_binop(op) != op_nop)
        return fpu_binary(node, FP_D, op);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_fbinary.\n" );
#endif
        return NULL;
    }

    size = 8;

    /*
     * Right operand -> memory EA.  Use size 8 with F_MEM so gen_deref does
     * not call do_extend(8->4), which used to emit move.f into An.
     */
    if (node->v.p[1]->nodetype == en_d_ref) {
        ap2 = gen_expr(node->v.p[1], F_MEM | F_IMMED, 8);
        make_legal(ap2, F_MEM | F_IMMED, 8);
    }
    else {
        ap2 = gen_expr(node->v.p[1], F_FREG | F_MEM, 8);
        make_legal(ap2, F_FREG | F_MEM, size);
    }
    if (ap2 != NULL && ap2->mode == am_freg)
        ap2 = check_float(ap2);
    ll_unindex(ap2);            /* the left operand takes D0:D1 */

    /* Left operand -> memory EA, then load into D0:D1 below. */
    if (node->v.p[0]->nodetype == en_d_ref) {
        ap1 = gen_expr(node->v.p[0], F_MEM | F_IMMED, 8);
        make_legal(ap1, F_MEM | F_IMMED, 8);
    }
    else {
        ap1 = gen_expr(node->v.p[0], F_FREG | F_MEM, 8);
        make_legal(ap1, F_FREG | F_MEM, size);
    }

    if (ap1 == NULL || ap2 == NULL)
        return (NULL);

    /*
     * D0:D1 take the left operand and the result: a live temporary there
     * (the 0/1 of a first comparison in (x < y) | (x <= y)) is pushed
     * first, or the load overwrote it.
     */
    if (ap1->mode != am_freg || (int) ap1->preg != 0) {
        apt = request_data(0);
        freeop(apt);
        apt = request_data(1);
        freeop(apt);
    }

    if (ap1->mode != am_freg || (int) ap1->preg != 0) {
        /* Load 64-bit value from memory into D0:D1. */
        if (ap1->mode == am_freg)
            ap1 = check_float(ap1);
        validate(ap1);
        load_pair(ap1);
    }
    else {
        validate(ap1);
    }

    /*
     * Soft-float ABI: A0 must address the 8-byte right operand.
     * Loading the left from 8(A0) leaves A0 as the struct base - lea
     * before .FD* so A0 becomes &double (was the Optimize.c crash).
     * am_areg / am_ind / 0(A0) already hold &double.
     *
     * If left load used A0 as base and right also needs that A0, validate
     * restored it; still lea when the EA is not already a naked pointer.
     */
    used = FALSE;
    validate(ap2);
    {
        int             a0_ok;

        a0_ok = 0;
        if ((int) ap2->preg == 0) {
            if (ap2->mode == am_areg || ap2->mode == am_ind)
                a0_ok = 1;
            else if (ap2->mode == am_indx && ap2->offset != NULL
                     && ap2->offset->nodetype == en_icon
                     && ap2->offset->v.i == 0)
                a0_ok = 1;
        }
        if (!a0_ok) {
            if (used = (!avail_addr(0)))
                gen_code(op_move, 4, makeareg((enum e_am) 0), push);
            gen_code(op_lea, 0, ap2, makeareg((enum e_am) 0));
        }
    }

    freeop(ap1);
    freeop(ap2);

    switch (op) {
    case op_fadd:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDadd", "MathIeeeDoubBasBase", 66, IEEE_A0);
        break;
    case op_fmul:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDmul", "MathIeeeDoubBasBase", 78, IEEE_A0);
        break;
    case op_fsub:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDsub", "MathIeeeDoubBasBase", 72, IEEE_A0);
        break;
    case op_fdiv:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDdiv", "MathIeeeDoubBasBase", 84, IEEE_A0);
        break;
    case op_fmod:
        PdcFlags |= PDC_IEEEDOUBLE;
        call_library(".FDmod");
        break;
    case op_cmp:
        PdcFlags |= PDC_IEEEDOUBLE;
        call_library(".FDcmp");     /* checks for NaN first */
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded binary floating operation\n" );
#endif
        break;
    }

    if (used)
        gen_code(op_move, 4, pop, makeareg((enum e_am) 0));

    /* a compare leaves -1/0/1/2 in D0 for gen_compare: no double to park */
    if (op == op_cmp)
        return make_immed(0L);
    return float_result_mem();
}

/*
 * generate code to evaluate a binary node and return the addressing mode of
 * the result.
 */

/*
 * The object x++ stores back to, across the library call that changes
 * D0/D1/A0/A1: an address in one of those is kept in a frame slot.
 * inc_hold() returns the slot (NULL: ap needs no temporary) and leaves
 * ap as (An); inc_target() is ap again after the call, to be freed.
 */
static struct amode *
inc_hold(ap)
    struct amode   *ap;
{
    struct amode   *an, *slot;

    if (ap->mode == am_direct || ap->mode == am_immed
        || ((int) ap->preg > 1
            && (ap->mode == am_ind || ap->mode == am_indx)))
        return NULL;
    ll_unindex(ap);
    if (ap->mode != am_ind) {
        validate(ap);
        an = copy_addr(ap);
        freeop(ap);
        ap->deep = 0;
        *ap = *temp_addr();
        gen_code(op_lea, 0, an, copy_addr(ap));
        ap->mode = am_ind;
    }
    lc_auto += 4;
    slot = make_autocon(-lc_auto);
    an = copy_addr(ap);
    an->mode = am_areg;
    gen_code(op_move, 4, an, copy_addr(slot));
    return slot;
}

static struct amode *
inc_target(ap, slot)
    struct amode   *ap, *slot;
{
    struct amode   *an;

    if (slot == NULL)
        return ap;
    an = temp_addr();
    gen_code(op_move, 4, slot, copy_addr(an));
    an->mode = am_ind;
    return an;
}

struct amode   *
gen_fsaincdec(node, flags, size, op)

/*
 * float postfix ++/-- (en_faincs).  Soft-float single: left in D0, right in
 * D1, .FSadd/.FSsub -> D0.  Must store the new value back through the lvalue
 * and return the old float (same contract as gen_faincdec for doubles).
 * The old gen_fsaincdec only computed FSadd into a temp and never wrote
 * memory - so f++ left f unchanged.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3, *apold, *slot;
    if (fpu_on() && node != NULL)
        return fpu_aincdec(node, FP_S, op);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_fsaincdec.\n" );
#endif
        return NULL;
    }

    size = 4;
    flags = F_MEM | F_ALL;

    /* Amount first (usually 1.0f / -1.0f) so D0 is free for the load. */
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED, size);
    make_legal(ap2, F_DREG | F_IMMED, size);

    /* Lvalue as memory - need an address we can store through. */
    ap1 = gen_expr(node->v.p[0], flags, size);
    make_legal(ap1, flags, size);

    if (ap1 == NULL || ap2 == NULL)
        return NULL;

    validate(ap1);
    validate(ap2);
    slot = inc_hold(ap1);

    ap3 = copy_addr(ap1);

    /* Postfix result = old value; push from memory before clobbering regs. */
    gen_code(op_move, 4, ap1, push);

    /* Soft-float single ABI: D0 = left (old), D1 = right (delta). */
    if (ap2->mode == am_dreg && (int) ap2->preg == 0) {
        gen_code(op_move, 4, ap2, makedreg((enum e_am) 1));
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 0));
    }
    else {
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 0));
        if (ap2->mode != am_dreg || (int) ap2->preg != 1)
            gen_code(op_move, 4, ap2, makedreg((enum e_am) 1));
    }

    freeop(ap1);
    freeop(ap2);

    switch (op) {
    case op_fadd:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSadd", "MathIeeeSingBasBase", 66, IEEE_REG);
        break;
    case op_fsub:
        PdcFlags |= PDC_IEEESINGLE;
        gen_ieee_call(".FSsub", "MathIeeeSingBasBase", 72, IEEE_REG);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded binary floating operation\n" );
#endif
        break;
    }

    ap3 = inc_target(ap3, slot);
    gen_code(op_move, 4, makedreg((enum e_am) 0), ap3);
    freeop(ap3);

    /* Restore postfix old value into D0 and hand it back in a temp. */
    gen_code(op_move, 4, pop, makedreg((enum e_am) 0));

    apold = temp_data();
    if ((int) apold->preg != 0)
        gen_code(op_move, 4, makedreg((enum e_am) 0), apold);

    return apold;
}

struct amode   *
gen_faincdec(node, flags, size, op)

/*
 * generate code to evaluate a binary node and return the addressing mode of
 * the result.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    int             used;
    struct amode   *ap1, *ap2, *ap3, *slot;
    if (fpu_on() && node != NULL)
        return fpu_aincdec(node, FP_D, op);
    flush_regs();               /* the call changes D0/D1/A0/A1 */


    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_faincdec.\n" );
#endif
        return NULL;
    }

    flags = F_MEM | F_IMMED;
    size = 8;

    /* size 8: avoid do_extend(8->4) -> move.f into An (see gen_fbinary). */
    ap2 = gen_expr(node->v.p[1], flags, 8);
    make_legal(ap2, flags, 8);

    ap1 = gen_expr(node->v.p[0], flags, 8);
    make_legal(ap1, flags, 8);

    if (ap1 == NULL || ap2 == NULL)
        return( NULL );

    validate( ap1 );
    validate( ap2 );

    slot = inc_hold(ap1);
    validate(ap2);
    ap3 = copy_addr( ap1 );

    make_legal(ap1, F_FREG, 8);
    validate(ap2);

    /*
     * Postfix ++/-- returns the old value: save D0:D1 on the stack
     * before .FD*, then pop after storing the new value into *ap3.
     * Do not call temp_float() between push and pop - it can push D0
     * and steal the saved pair (stack desync / hang).
     */
    gen_code(op_move, 4, makedreg((enum e_am) 0), push);
    gen_code(op_move, 4, makedreg((enum e_am) 1), push);

    used = FALSE;
    if (ap2->mode == am_freg)
        ap2 = check_float(ap2);

    /* Same A0 rule as gen_fbinary. */
    if (ap2->mode != am_dreg && ap2->mode != am_immed &&
        ap2->mode != am_freg) {
        int             a0_ok;

        a0_ok = 0;
        if ((int) ap2->preg == 0) {
            if (ap2->mode == am_areg || ap2->mode == am_ind)
                a0_ok = 1;
            else if (ap2->mode == am_indx && ap2->offset != NULL
                     && ap2->offset->nodetype == en_icon
                     && ap2->offset->v.i == 0)
                a0_ok = 1;
        }
        if (!a0_ok) {
            if (used = (!avail_addr(0)))
                gen_code(op_move, 4, makeareg((enum e_am) 0), push);
            gen_code(op_lea, 0, ap2, makeareg((enum e_am) 0));
        }
    }

    freeop(ap1);
    freeop(ap2);

    switch (op) {
    case op_fadd:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDadd", "MathIeeeDoubBasBase", 66, IEEE_A0);
        break;
    case op_fsub:
        PdcFlags |= PDC_IEEEDOUBLE;
        gen_ieee_call(".FDsub", "MathIeeeDoubBasBase", 72, IEEE_A0);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded binary floating operation\n" );
#endif
        break;
    }

    ap3 = inc_target(ap3, slot);
    gen_code(op_move, 4, makedreg((enum e_am) 0), make_delta( ap3, 0));
    gen_code(op_move, 4, makedreg((enum e_am) 1), make_delta( ap3, 4));

    freeop( ap3 );

    if (used)
        gen_code(op_move, 4, pop, makeareg((enum e_am) 0));

    /* Restore postfix old value into D0:D1, then park it. */
    gen_code(op_move, 4, pop, makedreg((enum e_am) 1));
    gen_code(op_move, 4, pop, makedreg((enum e_am) 0));

    return float_result_mem();
}

/*
 * __builtin_fabs (<math.h> maps fabs to it): load the double into D0:D1
 * as gen_fconvert does and clear the sign bit; no library call.
 */
struct amode   *
gen_builtin_fabs(arg)
    struct enode   *arg;
{
    struct amode   *ap1, *apt;

    ap1 = temp_data();          /* D0:D1 are written: push live ones */
    apt = temp_data();
    freeop(apt);
    freeop(ap1);
    ap1 = gen_expr(arg, F_MEM | F_IMMED, 8);
    make_legal(ap1, F_MEM | F_IMMED, 8);
    if (ap1 != NULL && ap1->mode == am_freg)
        ap1 = check_float(ap1);
    if (ap1 == NULL)
        return NULL;
    validate(ap1);
    load_pair(ap1);
    freeop(ap1);
    gen_code(op_bclr, 0, make_immed(31L), makedreg((enum e_am) 0));
    return float_result_mem();
}
