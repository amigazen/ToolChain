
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
 * $Log:	GenCode.c,v $
 * Revision 3.33  90/04/05  22:30:42  lionel
 * Changed library function callout to avoid collisions with user functions.
 * Added generation of unsigned *, /, and % expressions.
 * 
 * Revision 3.32  90/02/03  16:23:57  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * GenCode.c
 * 
 * This module contains all of the code generation routines for evaluating
 * expressions and conditions.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

extern char    *xalloc();
extern TYP      stdint;
extern int      gen_flibcall(struct enode *node, int argbytes);
extern int      gen_asmcall(struct enode *node, int argbytes);
extern int      gen_syscall(struct enode *node, int argbytes);
extern int      gen_tagcall(struct enode *node, int argbytes);
extern void     call_library();
extern void     gen_label();
extern void     make_legal();
extern void     validate();
extern void     freeop();
extern void     flush_regs();
extern void     genstmt();
extern int      type_size();
extern int      avail_data();
extern int      data_temp_free();
extern int      addr_temp_free();
extern struct amode *float_result_mem();

static int      inline_depth;

#define MAX_SHIFT   8

SYM            *gsearch();

struct amode   *temp_data(), *temp_addr(), *makeareg(), *makedreg();
struct amode   *copy_addr(), *temp_float();
struct amode   *request_addr(), *request_data(), *request_float();
struct amode   *request_reg();
struct amode   *make_autocon();
struct enode   *makenode();

struct amode   *gen_fsconvert(), *gen_fconvert();
struct amode   *gen_fsbinary(), *gen_fbinary();
extern struct amode *check_float();
int             real_size();
struct amode   *gen_fsunary(), *gen_funary();
struct amode   *gen_fsaincdec(), *gen_faincdec();
extern int      fpu_on(), fpu_cmp_pending;      /* GenFloat.c */
extern void     fpu_compare();
extern enum e_op fpu_cond_op();
extern struct amode *fpu_dresult();
static void     cmp_jump();

struct amode   *gen_stabn(), *gen_stabs();

extern long floatlit();
extern struct amode push[], pop[];
extern int      validate_into();
extern TYP     *call_noted_type();

struct amode   *gen_expr();                          /* forward declaration */
void            swap_nodes(), truejp(), falsejp(), gen_compare();   /* ditto               */
void            load_pair(), ll_unindex();

int
istemp(ap)
    struct amode   *ap;
{
    if (ap->mode == am_areg && (int) ap->preg <= 1)
        return TRUE;
    else if (ap->mode == am_dreg && (int) ap->preg <= 1)
        return TRUE;    /* D2 is a register variable (Analyze) */
    return FALSE;
}

struct amode   *
make_label(lab)

/*
 * construct a reference node for an internal label number.
 */
    int             lab;
{
    struct enode   *lnode;
    struct amode   *ap;

    lnode = (struct enode *) xalloc(SZ_ENODE);
    lnode->signedflag = 0;
    lnode->nodetype = en_labcon;
    lnode->v.i = lab;
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->signedflag = 0;
    ap->mode = am_direct;
    ap->offset = lnode;
    return ap;
}

struct amode   *
make_immed(i)

/*
 * make a node to reference an immediate value i.
 */
    long            i;
{
    struct amode   *ap;
    struct enode   *ep;

    ep = (struct enode *) xalloc(SZ_ENODE);
    ep->signedflag = 1;
    ep->nodetype = en_icon;
    ep->v.i = i;
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->signedflag = 1;
    ap->mode = am_immed;
    ap->offset = ep;
    return ap;
}

struct amode   *
make_indx(areg, disp)

/*
 * d16(An).  Built like make_immed (direct field stores, no makenode, no
 * later mutation of a makeareg result) so libcall `n(A7)` / `-lvo(A6)`
 * survive self-host the same way `addq #n,A7` already does.
 */
    int             areg;
    long            disp;
{
    struct amode   *ap;
    struct enode   *ep;

    ep = (struct enode *) xalloc(SZ_ENODE);
    ep->signedflag = 1;
    ep->nodetype = en_icon;
    ep->v.i = disp;
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->signedflag = 1;
    ap->mode = am_indx;
    ap->preg = (enum e_am) areg;
    ap->offset = ep;
    return ap;
}

struct amode   *
make_nacon(s)

/*
 * Absolute `_name`.  Same construction as make_immed so `#pragma libcall`
 * `move.l _SysBase,A6` is not an empty `move.l` (makenode + rewritten
 * makeareg left A68k with no operand).
 */
    char           *s;
{
    struct amode   *ap;
    struct enode   *ep;

    ep = (struct enode *) xalloc(SZ_ENODE);
    ep->signedflag = 1;
    ep->nodetype = en_nacon;
    ep->v.sp = s;
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->signedflag = 1;
    ap->mode = am_direct;
    ap->offset = ep;
    return ap;
}

struct amode   *
make_offset(node)

/*
 * make a direct reference to a node.
 */
    struct enode   *node;
{
    struct amode   *ap;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in make_offset.\n" );
#endif
        return NULL;
    }

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->signedflag = node->signedflag;
    ap->mode = am_direct;
    ap->offset = node;
    return ap;
}

struct amode   *
make_delta(ap1, delta)
    struct amode   *ap1;
    int             delta;
{
    if (ap1 == NULL || delta == 0)
        return (ap1);

    switch (ap1->mode) {
    case am_immed:
        ap1 = make_offset(ap1->offset); /* FALL THROUGH */
    case am_direct:
        {
            struct enode   *sumnode;

            if (ap1->offset != NULL && ap1->offset->nodetype == en_icon) {
                long sum;

                sum = icon_unpoison(ap1->offset->v.i) + (long) delta;
                if (d16_ok(sum)) {
                    ap1->offset = makenode(en_icon, sum, NULL);
                    break;
                }
            }
            sumnode = makenode(en_add, ap1->offset,
                makenode(en_icon, delta, NULL));
            ap1->offset = sumnode;
        }
        break;
    case am_ind:
        ap1->mode = am_indx;    /* 0(Ax) */
        ap1->offset = makenode(en_icon, delta, NULL);
        break;
    case am_indx:
        if (ap1->offset == NULL)
            break;
        if (ap1->offset->nodetype == en_icon) {
            long sum;

            /* past d16: PeepGen.c legal_far() */
            sum = icon_unpoison(ap1->offset->v.i) + (long) delta;
            ap1->offset = makenode(en_icon, sum, NULL);
        }
        break;
    case am_indx2:
    case am_indx3:
        /* d8(An,Xn): gen_index keeps d8 <= 119, so +4/+8 still fits */
        if (ap1->offset == NULL || ap1->offset->nodetype == en_icon) {
            long sum;

            sum = (ap1->offset == NULL ? 0L
                   : icon_unpoison(ap1->offset->v.i)) + (long) delta;
            if (sum >= -128L && sum <= 127L)
                ap1->offset = makenode(en_icon, sum, NULL);
        }
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded operand in make_delta\n" );
#endif
        break;
    }
    return (ap1);
}

/*
 * High / low halves of a 64-bit integer constant node.
 * Layout in memory and on the stack is m68k big-endian: hi at +0, lo at +4.
 */
static long
llcon_lo(ep)
    struct enode   *ep;
{
    if (ep == NULL)
        return 0L;
    return ep->v.i;
}

long
llcon_hi(ep)
    struct enode   *ep;
{
    if (ep == NULL)
        return 0L;
    if (ep->size == 8 && ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon)
        return ep->v.p[1]->v.i;
    if (!ep->signedflag)
        return 0L;
    return (ep->v.i < 0) ? -1L : 0L;
}

/*
 * Spill a 64-bit value (immediate or otherwise) to an 8-byte stack slot
 * and return a memory addressing mode for it.  Used so long long stays
 * a two-word memory object rather than a single D-register.
 */
struct amode *
ll_to_mem(ap)
    struct amode   *ap;
{
    struct amode   *mem, *dst;

    if (ap == NULL)
        return NULL;
    if (ap->mode == am_ind || ap->mode == am_indx || ap->mode == am_indx2
        || ap->mode == am_indx3 || ap->mode == am_direct || ap->mode == am_xpc)
        return ap;

    lc_auto += 8;
    mem = make_autocon(-lc_auto);
    dst = copy_addr(mem);

    if (ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_icon) {
        gen_code(op_move, 4, make_immed(llcon_hi(ap->offset)), dst);
        dst = make_delta(dst, 4);
        gen_code(op_move, 4, make_immed(llcon_lo(ap->offset)), dst);
    } else if (ap->mode == am_dreg) {
        /* Single D-reg held only a 32-bit view - zero-extend into the pair. */
        gen_code(op_move, 4, make_immed(0L), dst);
        dst = make_delta(dst, 4);
        gen_code(op_move, 4, ap, dst);
    } else if (ap->mode == am_freg) {
        /* a call's result in D0:D1, as in (n = f()) > 0 */
        gen_code(op_move, 4, makedreg((enum e_am) 0), dst);
        dst = make_delta(dst, 4);
        gen_code(op_move, 4, makedreg((enum e_am) 1), dst);
    } else {
        gen_code(op_move, 4, ap, dst);
        dst = make_delta(dst, 4);
        gen_code(op_move, 4, make_immed(0L), dst);
    }
    freeop(ap);
    return mem;
}

static int      am_uses_dreg();
static int      test_size();
static int      logic_sign();
static int      data_temps();

void
make_legal(ap, flags, size)

/*
 * make_legal will coerce the addressing mode in ap1 into a mode that is
 * satisfactory for the flag word.
 */
    struct amode   *ap;
    int             flags, size;
{
    struct amode   *ap2, *ap3, *mem;

    if (ap == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL pointer in make_legal\n" );
#endif
        return;
    }

    /*
     * Size-8 check must run before the "already in An/Dn" early returns.
     * Otherwise F_ALL|F_DREG accepts a single D-reg as a legal 64-bit
     * value and later code emits move.f / wrong soft-float setup.
     */
    if (size == 8 && !(flags & F_FREG)) {
        switch (ap->mode) {
        case am_ind:
        case am_indx:
        case am_indx2:
        case am_xpc:
        case am_direct:
        case am_indx3:
            if (flags & F_MEM)
                return;
            break;
        default:
            break;
        }
        mem = ll_to_mem(ap);
        ap->mode = mem->mode;
        ap->preg = mem->preg;
        ap->sreg = mem->sreg;
        ap->scale = mem->scale;
        ap->deep = mem->deep;
        ap->offset = mem->offset;
        ap->tempflag = 1;
        return;
    }

    if (((flags & F_VOL) == 0) || ap->tempflag) {
        switch (ap->mode) {
        case am_immed:
            if (flags & F_IMMED)
                if (ap->offset != NULL && ap->offset->nodetype != en_autocon)
                    return; /* mode ok */
            break;
        case am_areg:
            if (flags & F_AREG)
                return;
            break;
        case am_dreg:
            if (flags & F_DREG)
                return;
            break;
        case am_ind:
        case am_indx:
        case am_indx2:
        case am_xpc:
        case am_direct:
        case am_indx3:
            if (flags & F_MEM)
                return;
            break;
        case am_freg:
            if (flags & F_FREG)
                return;
            break;
        }
    }
    if (flags & F_DREG) {
        freeop(ap); /* maybe we can use it... */
        ap2 = temp_data();  /* allocate to dreg */
        if (ap->mode == am_immed && ap->offset->nodetype != en_icon) {
            ap3 = temp_addr();
            gen_code(op_move, size, ap, ap3);
            gen_code(op_move, size, ap3, ap2);
            freeop(ap3);
        }
        else {
            /*
             * Zero-fill first unless ap reads the destination register
             * (it would be cleared before it is read): mask after.
             */
            if (!ap->signedflag && size < 4 && am_uses_dreg(ap, (int) ap2->preg)) {
                gen_code(op_move, size, ap, ap2);
                gen_code(op_and, 4, make_immed(size == 1 ? 0xffL : 0xffffL), ap2);
            }
            else {
            if (!ap->signedflag && size < 4)
                gen_code(op_move, 4, make_immed((long) 0), ap2);
            if (ap->mode != am_areg || size != 1)
                gen_code(op_move, size, ap, ap2);
            else {  /* Can't do "move.b A0,D0" */
                gen_code(op_move, 2, ap, ap2);
                gen_code(op_and, 4, make_immed((long) 0xff), ap2);
            }
            }
        }
        ap->mode = ap2->mode;
        ap->preg = ap2->preg;
        ap->sreg = ap2->sreg;
        ap->scale = ap2->scale;
        ap->deep = ap2->deep;
        ap->signedflag = ap2->signedflag;
        ap->tempflag = 1;
        return;
    }

    if (flags & F_FREG) {
        if (ap->mode == am_dreg || ap->mode == am_immed) {
            /*
             * Integer in a double expression: convert with .Fl2d and park
             * in a fresh frame slot (not the shared float_auto).  Reusing
             * one slot for every make_legal F_FREG clobbered the previous
             * operand and left gen_fbinary with a dead EA - ac-self then
             * emitted empty "jsr" / "move.l" in getfrac (2nd Fl2d).
             */
            if (fpu_on()) {
                /* fmove.l <int>,FP0 / fmove.d FP0,slot */
                struct amode   *fp0;

                fp0 = (struct amode *) xalloc(sizeof(struct amode));
                fp0->mode = am_fpreg;
                fp0->preg = (enum e_am) 0;
                gen_code(op_fpmove, FP_L, ap, fp0);
                freeop(ap);
                ap3 = fpu_dresult();
            } else {
            if (ap->mode == am_immed) {
                gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
            } else if ((int) ap->preg != 0) {
                gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
            }
            PdcFlags |= PDC_IEEEDOUBLE;
            call_library(".Fl2d");
            freeop(ap);
            ap3 = float_result_mem();
            }
            ap->mode = ap3->mode;
            ap->preg = ap3->preg;
            ap->sreg = ap3->sreg;
            ap->scale = ap3->scale;
            ap->deep = ap3->deep;
            ap->offset = ap3->offset;
            ap->signedflag = ap3->signedflag;
            ap->tempflag = 1;
        } else if (ap->mode == am_areg) {
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- Error in make_legal\n" );
#endif
        } else {
            validate(ap);
            ap2 = copy_addr(ap);
            freeop(ap);
            ap3 = temp_float();
            load_pair(ap2);

            ap->mode = ap3->mode;
            ap->preg = ap3->preg;
            ap->sreg = ap3->sreg;
            ap->scale = ap3->scale;
            ap->deep = ap3->deep;
            ap->signedflag = ap3->signedflag;
            ap->tempflag = 1;
        }
        return;
    }

    /* Must be (flags & F_AREG) */

    if (size == 1) {
        ap2 = temp_data();
        if (!ap->signedflag)
            gen_code(op_move, 4, make_immed((long) 0), ap2);
        gen_code(op_move, 1, ap, ap2);
        if (ap->signedflag)
            gen_code(op_ext, 2, ap2, NULL);

        freeop( ap );

        ap3 = temp_addr();
        gen_code(op_move, 2, ap2, ap3);
        freeop(ap2);

        ap->mode = ap3->mode;
        ap->preg = ap3->preg;
        ap->sreg = ap3->sreg;
        ap->scale = ap3->scale;
        ap->deep = ap3->deep;
        ap->signedflag = ap3->signedflag;
        ap->tempflag = 1;
        return;
    }

    freeop(ap);
    ap2 = temp_addr();
    if (!equal_address(ap, ap2))
        gen_code(op_move, size, ap, ap2);

    ap->mode = ap2->mode;
    ap->preg = ap2->preg;
    ap->sreg = ap2->sreg;
    ap->scale = ap2->scale;
    ap->deep = ap2->deep;
    ap->signedflag = ap2->signedflag;
    ap->tempflag = 1;
}

void
do_extend(ap, isize, osize, flags, is_signed)

/*
 * if isize is not equal to osize then the operand ap will be loaded into a
 * register (if not already) and if osize is greater than isize it will be
 * extended to match.
 */
    struct amode   *ap;
    int             isize, osize, flags, is_signed;
{
    struct amode   *ap1;

    if (ap == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in do_extend.\n" );
#endif
        return;
    }

    if (isize == osize)
        return;

    /*
     * do_extend used to strip F_MEM then make_legal(..., isize) with only
     * F_AREG|F_DREG.  For a double EA requested as size 4 (soft-float wants
     * the address, not a load), that became flags==0 / size 8 and fell into
     * the A-reg path -> illegal "move.f 8(A0),A0".  64-bit objects stay in
     * memory; there is no 68000 sign-extend between 4 and 8 via An/Dn.
     */
    if (isize == 8 || osize == 8)
        return;

    /*
     * A register variable is extended in a copy: ext / the zero-extend
     * write-back changed the variable itself ((unsigned char)c with c in
     * D4 left c truncated).
     */
    if ((ap->mode == am_dreg || ap->mode == am_areg) && !istemp(ap)) {
        ap1 = temp_data();
        gen_code(op_move, 4, ap, ap1);
        ap->mode = am_dreg;
        ap->preg = ap1->preg;
        ap->deep = ap1->deep;
        ap->tempflag = ap1->tempflag;
        /*
         * signedflag 0 below means "zero-extended already"; an unsigned
         * char / short variable holds only its low bits, so mask the
         * copy: d = uc = x + 3 took all 32 bits of the register.
         */
        ap->signedflag = 1;
    }

    /*
     * Unsigned byte/word from memory: moveq #0,Dn / move.b <ea>,Dn
     * (12 cycles) instead of a load and a mask or a second register.
     * Only when the address holds no data temporary, which would be
     * freed after Dn was taken.
     */
    if (!is_signed && osize == 4 && (isize == 1 || isize == 2)
        && (flags & F_DREG) && ap->mode != am_areg && ap->mode != am_dreg
        && ap->mode != am_immed && data_temps(ap) == 0) {
        ap1 = temp_data();
        gen_code(op_moveq, 0, make_immed(0L), ap1);
        gen_code(op_move, isize, ap, ap1);
        freeop(ap);
        ap->mode = am_dreg;
        ap->preg = ap1->preg;
        ap->deep = ap1->deep;
        ap->tempflag = 1;
        ap->signedflag = 0;
        return;
    }

    if (ap->mode != am_areg && ap->mode != am_dreg)
        make_legal(ap, flags & (F_AREG | F_DREG), isize);

    if (ap->mode == am_areg) {
        if (is_signed)
            return; /* extend is automagic */
        ap1 = temp_addr();
        gen_code(op_move, 4, make_immed((long) 0), ap1);
        gen_code(op_move, isize, ap, ap1);
        freeop(ap);
        ap->preg = ap1->preg;
        ap->deep = ap1->deep;
    }

    if (is_signed) {
        switch (isize) {
        case 1:
            gen_code(op_ext, 2, ap, NULL);
        case 2:
            if (osize == 4)
                gen_code(op_ext, 4, ap, NULL);
        }
        ap->signedflag = 1;
    }
    else {
        if (ap->signedflag) {
            if (ap->mode == am_dreg && istemp(ap))
                gen_code(op_and, 4,
                         make_immed(isize == 1 ? 0xFFL : 0xFFFFL), ap);
            else {
                ap1 = temp_data();
                gen_code(op_move, 4, make_immed((long) 0), ap1);
                gen_code(op_move, isize, ap, ap1);
                gen_code(op_move, 4, ap1, ap);
                freeop(ap1);
            }
        }
        ap->signedflag = 0;
    }
}

static void
fixicon(node)
    struct enode   *node;
{
    /* Recover SAS/C sizeof poison; keep genuine values past +/-32K. */
    if (node != NULL && node->nodetype == en_icon)
        node->v.i = icon_unpoison(node->v.i);
}

int
isshort(node)

/*
 * return true if the node passed can be generated as a short offset.
 */
    struct enode   *node;
{
    long            v;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in isshort.\n" );
#endif
        return FALSE;
    }
    if (node->nodetype != en_icon)
        return FALSE;
    v = icon_unpoison(node->v.i);
    return d16_ok(v);
}

int
isbyte(node)

/*
 * return trues if the node passed can be evaluated as a byte offset.
 */
    struct enode   *node;
{
    long            v;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in isbyte.\n" );
#endif
        return FALSE;
    }
    if (node->nodetype != en_icon)
        return FALSE;
    v = icon_unpoison(node->v.i);
    return (-128 <= v && v <= 127);
}

/*
 * Sign- or zero-extend the low byte or word of data register ap to a long.
 */
static void
extend_low(ap, isize, is_signed)
    struct amode   *ap;
    int             isize, is_signed;
{
    if (is_signed) {
        if (isize == 1)
            gen_code(op_ext, 2, ap, NULL);
        gen_code(op_ext, 4, ap, NULL);
    } else {
        gen_code(op_and, 4, make_immed(isize == 1 ? 0xFFL : 0xFFFFL), ap);
    }
    ap->signedflag = is_signed;
}

struct amode   *
gen_extend(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;
    struct enode   *ch;
    int             siz1, siz2, is_signed, nsz;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_extend.\n" );
#endif
        return NULL;
    }


    siz1 = size;
    siz2 = 4;
    is_signed = 1;

    switch (node->v.p[0]->nodetype) {
    case en_ub_ref:
        is_signed = 0;  /* Fall through */
    case en_b_ref:
        siz1 = 1;
        break;
    case en_uw_ref:
        is_signed = 0;  /* Fall through */
    case en_w_ref:
        siz1 = 2;
        break;
    case en_tempref:
        is_signed = node->signedflag;
        break;
    }

    switch (node->nodetype) {
    case en_cbl:
        siz1 = 1;
        siz2 = 4;
        break;
    case en_cwl:
        siz1 = 2;
        siz2 = 4;
        break;
    }

    /*
     * en_cbl / en_cwl carry the signedness of the C type converted from
     * (Force.c sets signedflag on every one), which a cast can make differ
     * from the load beneath it: (unsigned char)c is an unsigned en_cbl
     * over a signed en_b_ref.
     */
    if (node->nodetype == en_cbl || node->nodetype == en_cwl) {
        is_signed = node->signedflag;
        ch = node->v.p[0];
        /*
         * A cast narrowing a wider value ((unsigned char)i): evaluate it
         * whole in a scratch register and extend its low byte or word.
         */
        if (ch->nodetype == en_tempref)
            nsz = (ch->size == 1 || ch->size == 2) ? ch->size : 4;
        else
            nsz = test_size(ch);    /* u * -255 is an int, not a word */
        {
            if (nsz > siz1 && nsz <= 4) {
                ap1 = gen_expr(ch, F_DREG | F_VOL, 4);
                make_legal(ap1, F_DREG | F_VOL, 4);
                extend_low(ap1, siz1, is_signed);
                make_legal(ap1, flags, siz2);
                return ap1;
            }
        }
    }

    /*
     * A char/short register variable: gen_expr extends the register in
     * place with the variable's own signedness ((long) r gave move.l).
     * A cast to the other signedness extends a copy instead.
     */
    if (node->v.p[0]->nodetype == en_tempref
        && (node->v.p[0]->size == 1 || node->v.p[0]->size == 2)) {
        ap1 = gen_expr(node->v.p[0], F_ALL, siz2);
        make_legal(ap1, flags, siz2);
        if ((node->nodetype == en_cbl || node->nodetype == en_cwl)
            && node->v.p[0]->size == siz1
            && (node->v.p[0]->signedflag != 0) != (is_signed != 0)) {
            if (ap1->mode == am_dreg && istemp(ap1)) {
                /* make_legal(F_VOL) copied it: extend that copy */
                extend_low(ap1, siz1, is_signed);
                make_legal(ap1, flags, siz2);
                return ap1;
            }
            ap2 = temp_data();
            gen_code(op_move, 4, ap1, ap2);
            freeop(ap1);
            extend_low(ap2, siz1, is_signed);
            make_legal(ap2, flags, siz2);
            return ap2;
        }
        return ap1;
    }

    /*
     * Unsigned byte/word load: moveq #0,Dn / move.b <ea>,Dn into a
     * fresh register, when the address holds no data temporary (that
     * would be freed after Dn was taken).
     */
    if (!is_signed && (flags & F_DREG) && siz2 == 4
        && ((siz1 == 1 && node->v.p[0]->nodetype == en_ub_ref)
            || (siz1 == 2 && node->v.p[0]->nodetype == en_uw_ref))) {
        ap1 = gen_expr(node->v.p[0], F_MEM, siz1);
        if (ap1->mode != am_dreg && ap1->mode != am_areg
            && ap1->mode != am_immed && data_temps(ap1) == 0) {
            ap2 = temp_data();
            gen_code(op_moveq, 0, make_immed(0L), ap2);
            gen_code(op_move, siz1, ap1, ap2);
            freeop(ap1);
            ap2->signedflag = 0;
            make_legal(ap2, flags, siz2);
            return ap2;
        }
        do_extend(ap1, siz1, siz2, flags, is_signed);
        make_legal(ap1, flags, siz2);
        return ap1;
    }

    ap1 = gen_expr(node->v.p[0], flags, siz1);
    do_extend(ap1, siz1, siz2, flags, is_signed);
    make_legal(ap1, flags, siz2);

    return (ap1);
}

/* a plain constant in d8 range (no SAS/C sizeof poison) */
static int
icon_d8(ep)
    struct enode   *ep;
{
    /* <= 119: make_delta adds up to 8 for the halves of a wide value */
    return ep != NULL && ep->nodetype == en_icon
        && ep->v.i >= -128L && ep->v.i <= 119L;
}

/*
 * An + index and (An + index) + d8 with An a register variable:
 * d8(An,Dn.l).  gen_index otherwise copied the index to A0 and added An
 * (move.l D0,A0 / add.l A2,A0 / (A0)) on every array access.
 */
static struct amode *
gen_index_regbase(node)
    struct enode   *node;
{
    struct enode   *l, *r, *base, *idx;
    struct amode   *ap1, *ap2;
    long            disp;

    l = node->v.p[0];
    r = node->v.p[1];
    disp = 0;
    if (icon_d8(r) && l->nodetype == en_add) {
        disp = r->v.i;
        r = l->v.p[1];
        l = l->v.p[0];
    }
    if (l->nodetype == en_tempref && l->v.i >= 8) {
        base = l;
        idx = r;
    }
    else if (r->nodetype == en_tempref && r->v.i >= 8) {
        base = r;
        idx = l;
    }
    else
        return NULL;
    if (idx->nodetype == en_icon || idx->nodetype == en_add
        || (idx->nodetype == en_tempref && idx->v.i >= 8)
        || natural_size(idx) > 4 || real_size(idx) != 0)
        return NULL;
    ap2 = gen_expr(idx, F_DREG, 4);
    make_legal(ap2, F_DREG, 4);
    ap1 = (struct amode *) xalloc(sizeof(struct amode));
    ap1->mode = am_indx2;
    ap1->scale = 0;
    ap1->preg = (enum e_am) (base->v.i - 8);
    ap1->sreg = ap2->preg;
    ap1->deep = ap2->deep;
    ap1->tempflag = 0;
    ap1->offset = makenode(en_icon, disp, NULL);
    return ap1;
}

/*
 * 68020 scaled index: i << k or i * 2^k (k = 1..3) as an index register
 * scaled by the hardware.  Returns i and sets *scale, else NULL.
 */
static int      cpu020();

static struct enode *
scaled_index(ep, scale)
    struct enode   *ep;
    int            *scale;
{
    long            k;

    if (ep == NULL || !cpu020() || ep->v.p[1] == NULL
        || ep->v.p[1]->nodetype != en_icon)
        return NULL;
    k = ep->v.p[1]->v.i;
    switch (ep->nodetype) {
    case en_lsh:
        if (k < 1 || k > 3)
            return NULL;
        break;
    case en_mul:
    case en_umul:
        if (k == 2)
            k = 1;
        else if (k == 4)
            k = 2;
        else if (k == 8)
            k = 3;
        else
            return NULL;
        break;
    default:
        return NULL;
    }
    if (natural_size(ep->v.p[0]) != 4 || real_size(ep->v.p[0]) != 0)
        return NULL;
    *scale = (int) k;
    return ep->v.p[0];
}

/*
 * base + idx [+ d8] as d8(An,Dn.l[*s]) when at most one of An/Dn is a
 * temporary (freeop releases one): a data register variable index with
 * any base, or a register-variable base with any 32-bit index.  Saves
 * the move/asl/add.l Dn,An of the general path; on 68020 the scale is
 * free.
 */
static struct amode *
gen_index_dreg(node)
    struct enode   *node;
{
    struct enode   *l, *r, *base, *idx, *x;
    struct amode   *ap1, *ap2;
    long            disp;
    int             scale, k;

    l = node->v.p[0];
    r = node->v.p[1];
    disp = 0;
    if (icon_d8(r) && l->nodetype == en_add) {
        disp = r->v.i;
        r = l->v.p[1];
        l = l->v.p[0];
    }
    for (k = 0; k < 2; k++) {
        base = k ? r : l;
        idx = k ? l : r;
        scale = 0;
        if ((x = scaled_index(idx, &scale)) == NULL)
            x = idx;
        if (x->nodetype == en_tempref && x->v.i < 8
            && natural_size(x) == 4 && base->nodetype != en_icon
            && natural_size(base) == 4 && real_size(base) == 0)
            break;
        if (scale != 0 && base->nodetype == en_tempref && base->v.i >= 8
            && x->nodetype != en_icon)
            break;
    }
    if (k == 2)
        return NULL;
    ap1 = gen_expr(base, F_AREG, 4);
    make_legal(ap1, F_AREG, 4);
    if (ap1->mode != am_areg)
        return NULL;            /* cannot happen after make_legal */
    if (x->nodetype == en_tempref && x->v.i >= 8) {
        /* an address register variable as the index: d8(An,Am.l*s) */
        ap1->mode = am_indx3;
        ap1->sreg = (enum e_am) (x->v.i - 8);
    }
    else if (x->nodetype == en_tempref) {
        ap1->mode = am_indx2;
        ap1->scale = 0;
        ap1->sreg = (enum e_am) x->v.i;
    }
    else {
        ap2 = gen_expr(x, F_DREG, 4);
        make_legal(ap2, F_DREG, 4);
        ap1->mode = am_indx2;
        ap1->scale = 0;
        ap1->sreg = ap2->preg;
        ap1->deep = ap2->deep;
    }
    ap1->scale = (char) scale;
    ap1->tempflag = 0;
    ap1->offset = makenode(en_icon, disp, NULL);
    return ap1;
}

static int      is_llcmp();

/* Scc for a 32-bit (or float) relational node in a value context */
static enum e_op
setcc_op(node)
    struct enode   *node;
{
    if (is_llcmp(node) || is_ll_expr(node))
        return op_nop;
    switch (node->nodetype) {
    case en_eq:
        return op_seq;
    case en_ne:
        return op_sne;
    case en_lt:
        return op_slt;
    case en_le:
        return op_sle;
    case en_gt:
        return op_sgt;
    case en_ge:
        return op_sge;
    case en_ult:
        return op_scs;
    case en_ule:
        return op_sls;
    case en_ugt:
        return op_shi;
    case en_uge:
        return op_scc;
    default:
        return op_nop;
    }
}

struct amode   *
gen_index(node)

/*
 * generate code to evaluate an index node (^+) and return the addressing
 * mode of the result. This routine takes no flags since it always returns
 * either am_ind or am_indx.
 */
    struct enode   *node;
{
    struct amode   *ap1, *ap2, *ap3;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_index.\n" );
#endif
        return NULL;
    }
    if (node->v.p[0]->nodetype == en_tempref &&
        node->v.p[1]->nodetype == en_tempref &&
        (node->v.p[0]->v.i >= 8 || node->v.p[1]->v.i >= 8)) {
        /* both nodes are registers, one is address */
        if (node->v.p[0]->v.i < 8) {
            ap1 = gen_expr(node->v.p[1], F_AREG, 4);
            make_legal(ap1, F_AREG, 4);
            ap1->sreg = (enum e_am) (node->v.p[0]->v.i);
            ap1->mode = am_indx2;   /* 0(Ax,Dx) */
            ap1->scale = 0;
            ap1->offset = makenode(en_icon, NULL, NULL);
            return ap1;
        }
        ap1 = gen_expr(node->v.p[0], F_AREG, 4);
        make_legal(ap1, F_AREG, 4);
        ap2 = gen_expr(node->v.p[1], F_AREG | F_DREG, 4);
        make_legal(ap1, F_AREG | F_DREG, 4);
        if (ap2->mode == am_dreg) {
            ap1->mode = am_indx2;
            ap1->scale = 0;
            ap1->sreg = ap2->preg;
            ap1->deep = ap2->deep;
        }
        else {
            ap1->mode = am_indx3;
            ap1->scale = 0;
            ap1->sreg = ap2->preg;
            ap1->deep = ap2->deep;
        }
        ap1->offset = makenode(en_icon, NULL, NULL);
        return ap1;
    }

    if ((ap1 = gen_index_dreg(node)) != NULL)
        return ap1;
    if ((ap1 = gen_index_regbase(node)) != NULL)
        return ap1;

    ap1 = gen_expr(node->v.p[0], F_AREG | F_IMMED, 4);
    make_legal(ap1, F_AREG | F_IMMED, 4);

    if (ap1->mode == am_immed && isshort(ap1->offset)) {
        ap2 = gen_expr(node->v.p[1], F_AREG, 4);
        make_legal( ap2, F_AREG, 4 );
        fixicon(ap1->offset);
        ap2->mode = am_indx;
        ap2->offset = ap1->offset;
        return ap2;
    }

    make_legal(ap1, F_AREG, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4); /* get right op */

    if ((ap2->mode == am_immed && isshort(ap2->offset))
         && ap1->mode == am_areg) { /* make am_indx */
        struct enode   *offset_node;

        offset_node = ap2->offset;
        fixicon(offset_node);
        freeop(ap2);
        freeop(ap1);
        ap1 = request_reg(ap1);
        ap1->mode = am_indx;
        ap1->offset = offset_node;
        return ap1;
    }

    /*
     * A local's address is no constant: #off(A5) would stay A5-relative
     * after the frame goes (PeepGen opt_omit_frame).  lea it instead.
     */
    if (ap2->mode == am_immed && ap2->offset != NULL
        && ap2->offset->nodetype == en_autocon)
        make_legal(ap2, F_AREG, 4);

    validate(ap2);
    validate(ap1);

    if (istemp(ap1)) {
        gen_code(op_add, 4, ap2, ap1);  /* add left to address reg  */
        ap1->mode = am_ind; /* make indirect        */
        freeop(ap2);    /* release any temps in ap2 */
        return ap1; /* return indirect      */
    }
    else if (istemp(ap2)) {
        make_legal(ap2, F_AREG, 4);
        gen_code(op_add, 4, ap1, ap2);  /* add right to address reg */
        ap2->mode = am_ind; /* make indirect        */
        freeop(ap1);
        /*
         * Do not request_reg(ap2): it re-allocates the same A0/A1 and
         * gen_push-spills the live pointer onto the stack with no matching
         * pop - stack leak that trashes argv during getopt (ac-self
         * "can't open input ahafadaba...").
         */
        return ap2;
    }
    else {
        ap3 = temp_addr();
        gen_code(op_move, 4, ap1, ap3);
        gen_code(op_add, 4, ap2, ap3);  /* add left to address reg  */
        ap3->mode = am_ind;             /* make indirect        */
        freeop(ap2);                    /* release any temps in ap2 */
        freeop(ap1);
        return ap3;
    }
}


/*
 * Recover a size/offset that SAS/C may have folded as (e_sc<<16)|n.
 * Unlike ICON16L, keeps genuine values outside signed-16 (large frames).
 */
long
icon_unpoison(v)
    long            v;
{
    unsigned long   u;
    unsigned long   hi;
    long            lo;

    /*
     * The (e_sc<<16)|n poison came from enum parameters passed as words
     * (fixed at the source: declare() takes int).  Stripping a high word
     * of 1..255 also cut every genuine 64K..16M value: char loc[70000]'s
     * loc[69999] became 4463(A0), char b[70000] got 4464 bytes.  Values
     * now pass through unchanged.
     */
    (void) lo;
    (void) u;
    (void) hi;
    return v;
}

int
d16_ok(v)
    long            v;
{
    return (v >= -32768L && v <= 32767L);
}

/*
 * Frame local/param addressing.  (d16,An) spans +/-32K; an offset past
 * that is written all the same, and PeepGen.c legal_far() makes it legal
 * last of all.  It took an address temporary here, but the slot may be
 * named where A0/A1 already hold arguments of a call.
 */
struct amode   *
make_frame_ref(off)
    long            off;
{
    struct amode   *ap1;

    off = frame_disp(icon_unpoison(off));
    ap1 = (struct amode *) xalloc(sizeof(struct amode));
    ap1->signedflag = 1;
    ap1->mode = am_indx;
    ap1->preg = (enum e_am) frame_areg();
    ap1->deep = 0;
    ap1->offset = makenode(en_icon, off, NULL);
    return ap1;
}

struct amode   *
make_autocon(lab)
    int             lab;
{

    /*
     * Always allocate.  A bare
     *   if (omit_frame && lab < 0)
     * #if AC_DEBUG
     *       fprintf(...);
     * #endif
     *   ap1 = xalloc(...);
     * made xalloc the if-body when AC_DEBUG was off - framed functions
     * then skipped allocation and wrote through a stale A2 (often
     * &call_library after gen_fsconvert's lea).  That smashed the first
     * soft-float helper; getfrac's 2nd .Fl2d became an empty "jsr".
     */
#if AC_DEBUG
    if (omit_frame && lab < 0)
        fprintf(AC_DIAG_STREAM,
            "DIAG -- frame slot requested in frameless function\n");
#endif
    return make_frame_ref((long) lab);
}

/*
 * Address register used for locals/params: A7 when frameless, else -f frame.
 */
int
frame_areg()
{
    if (omit_frame)
        return 7;
    if (frame_pseudo)
        return AREG_FRAME;  /* rewritten to A7 or A5 by opt_omit_frame */
    return Options.Frame;
}

/*
 * Param offsets are laid out as if link ran (first arg at 8). Without a
 * frame they live at 4(A7), or 4+4*k(A7) after saving k longwords.
 */
long
frame_disp(off)
    long            off;
{
    int             k;
    int             m;

    if (!omit_frame)
        return off;
    if (off <= 0)
        return off;
    k = 0;
    for (m = save_mask; m != 0; m >>= 1) {
        if (m & 1)
            ++k;
    }
    return off - 4L + (4L * (long) k);
}


int             natural_size();

struct amode   *
gen_deref(node, flags, size)

/*
 * return the addressing mode of a dereferenced node.
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;
    int             siz1;
    int             is_signed;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_deref.\n" );
#endif
        return NULL;
    }

    is_signed = 1;

    /*
     * *(side, addr): a compound literal's initializers ahead of its
     * address.  Run them, then dereference addr as usual.
     */
    if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_void) {
        struct enode   *cm;

        cm = node->v.p[0];
        ap1 = gen_expr(cm->v.p[0], F_ALL | F_NOVALUE,
                       natural_size(cm->v.p[0]));
        freeop(ap1);
        node->v.p[0] = cm->v.p[1];
        ap1 = gen_deref(node, flags, size);
        node->v.p[0] = cm;
        return ap1;
    }

    switch (node->nodetype) {   /* get load size */
    case en_ub_ref:
        is_signed = 0;  /* Fall through */
    case en_b_ref:
        siz1 = 1;
        break;
    case en_uw_ref:
        is_signed = 0;  /* Fall through */
    case en_w_ref:
        siz1 = 2;
        break;
    case en_ul_ref:
        is_signed = 0;  /* Fall through */
    case en_l_ref:
    case en_m_ref:
    case en_f_ref:
        siz1 = 4;
        break;
    case en_ull_ref:
        is_signed = 0;  /* Fall through */
    case en_ll_ref:
        siz1 = 8;  /* 64-bit long long */
        break;
    case en_d_ref:
        siz1 = 8;
        break;
    }

    /*
     * Double frame locals must use the autocon path below (n(A5)).
     * The old catch-all for every en_d_ref ran first, turned #autocon
     * into a temp An via peep (lea -> am_direct), then returned 0(An).
     * A later lea of that amode could emit "lea ,A0" (A68k error) -
     * seen compiling getfrac's ((double)digs)/scale in selfhost-ac.
     */
    if (node->nodetype == en_d_ref
        && node->v.p[0] != NULL
        && node->v.p[0]->nodetype != en_autocon
        && node->v.p[0]->nodetype != en_add) {
        /*
         * Label/global doubles: keep am_direct so soft-float can
         * lea Lxxx,A0 once.  Loading into An then returning 0(An)
         * forced gen_fbinary to push/lea around every .FD* call.
         */
        if (node->v.p[0]->nodetype == en_labcon
            || node->v.p[0]->nodetype == en_nacon) {
            ap1 = gen_expr(node->v.p[0], F_IMMED | F_ALL, 4);
            if (ap1->mode == am_immed) {
                ap1->mode = am_direct;
                ap1->signedflag = 1;
                return ap1;
            }
        }
        ap1 = gen_expr(node->v.p[0], F_ALL, 4);
        if (ap1->mode == am_areg) {
            ap1->signedflag = 1;
            ap1->mode = am_indx;
            ap1->offset = makenode(en_icon, (long) 0, NULL);
            return ap1;
        }
        ap2 = temp_addr();
        gen_code(op_move, 4, ap1, ap2);
        freeop(ap1);
        ap2->signedflag = 1;
        ap2->mode = am_indx;
        ap2->offset = makenode(en_icon, (long) 0, NULL);
        return ap2;
    }

    /*
     * *(&local + k): a constant member or element of a frame object is
     * k+off(A5).  gen_index gave "lea off(A5),A0 / op k(A0)" for every
     * w[1] and t.b (an A temp and 4 bytes each).
     */
    if (node->v.p[0]->nodetype == en_add) {
        struct enode   *a0, *a1;

        a0 = node->v.p[0]->v.p[0];
        a1 = node->v.p[0]->v.p[1];
        if (a0 != NULL && a1 != NULL && a0->nodetype == en_icon
            && a1->nodetype == en_autocon) {
            a0 = a1;
            a1 = node->v.p[0]->v.p[0];
        }
        /* same side of the frame (frame_disp moves only args, off > 0) */
        if (a0 != NULL && a1 != NULL && a0->nodetype == en_autocon
            && a1->nodetype == en_icon
            && (a0->v.i > 0) == (a0->v.i + a1->v.i > 0)) {
            ap1 = make_frame_ref(icon_unpoison(a0->v.i)
                                 + icon_unpoison(a1->v.i));
            ap1->signedflag = a0->signedflag;
            do_extend(ap1, siz1, size, flags, is_signed);
            make_legal(ap1, flags, size);
            return ap1;
        }
    }
    if (node->v.p[0]->nodetype == en_add) {
        ap1 = gen_index(node->v.p[0]);
        do_extend(ap1, siz1, size, flags, is_signed);
        make_legal(ap1, flags, size);
        return ap1;
    }
    else if (node->v.p[0]->nodetype == en_autocon) {
        ap1 = make_frame_ref(node->v.p[0]->v.i);
        ap1->signedflag = node->v.p[0]->signedflag;
        do_extend(ap1, siz1, size, flags, is_signed);
        make_legal(ap1, flags, size);
        return ap1;
    }

    ap1 = gen_expr(node->v.p[0], F_AREG | F_IMMED, 4);  /* generate address */
    make_legal(ap1, F_AREG | F_IMMED, 4);

    if (ap1->mode == am_areg) {
        ap1->mode = am_ind;
        do_extend(ap1, siz1, size, flags, is_signed);
        make_legal(ap1, flags, size);
        return ap1;
    }
    ap1->mode = am_direct;
    do_extend(ap1, siz1, size, flags, is_signed);
    make_legal(ap1, flags, size);
    return ap1;
}

struct amode   *
gen_unary(node, flags, size, op)

/*
 * generate code to evaluate a unary minus or complement.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap, *ap3;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_unary.\n" );
#endif
        return NULL;
    }

    if (size == 8)      /* long long goes to gen_llunary */
        size = 4;

    ap = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap, F_DREG, 4);

    if (istemp(ap)) {
        gen_code(op, size, ap, NULL);
        make_legal(ap, flags, size);
        return ap;
    }

    ap3 = temp_data();

    gen_code(op_move, size, ap, ap3);
    freeop(ap);
    gen_code(op, size, ap3, NULL);
    make_legal(ap3, flags, size);
    return ap3;
}

/*
 * An operand that needs no temporary to read at this size: a constant,
 * a long register variable, or a long in memory at a fixed address.
 */
static int
bin_leaf(ep, size)
    struct enode   *ep;
    int             size;
{
    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_icon:
        return 1;
    case en_tempref:
        return ep->v.i < 8 && (ep->size == 4 || ep->size == 0
                               || ep->size == size);
    case en_l_ref:
    case en_ul_ref:
        if (size != 4)
            return 0;
        switch (ep->v.p[0]->nodetype) {
        case en_autocon:
        case en_labcon:
        case en_nacon:
            return 1;
        }
        return 0;
    }
    return 0;
}

/*
 * Data registers an expression needs while it is evaluated (Sethi-Ullman,
 * counting only D0/D1), or -1 if it has calls, stores or anything else
 * whose order must stay as written.
 */
static int
bin_need(ep)
    struct enode   *ep;
{
    int             l, r;

    if (ep == NULL)
        return -1;
    switch (ep->nodetype) {
    case en_icon: case en_labcon: case en_nacon: case en_autocon:
    case en_tempref:
        return 0;
    case en_b_ref: case en_ub_ref: case en_w_ref: case en_uw_ref:
    case en_l_ref: case en_ul_ref:
        l = bin_need(ep->v.p[0]);
        return l < 0 ? -1 : (l < 1 ? 1 : l);
    case en_cbl: case en_cbw: case en_cwl: case en_uminus: case en_compl:
        l = bin_need(ep->v.p[0]);
        return l < 0 ? -1 : (l < 1 ? 1 : l);
    case en_add: case en_sub: case en_and: case en_or: case en_xor:
    case en_lsh: case en_rsh:
        l = bin_need(ep->v.p[0]);
        r = bin_need(ep->v.p[1]);
        if (l < 0 || r < 0)
            return -1;
        if (l == r)
            return l + 1;
        return l > r ? l : r;
    default:
        return -1;
    }
}

struct amode   *
gen_binary(node, flags, size, op)

/*
 * generate code to evaluate a binary node and return the addressing mode of
 * the result.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_binary.\n" );
#endif
        return NULL;
    }

    if (size == 8)      /* If part of a double expression do in
                 * integer */
        size = 4;

    /*
     * a + b, a & b, a | b: the side needing more temporaries first, so
     * the other side's value is not pushed round it (fillbuf's
     * (bitbuf << n) + (subbitbuf >> (8 - n)): move.l D0,-(A7) / (A7)+).
     */
    if (op != op_sub) {
        int             nl, nr;
        struct enode   *t;

        nl = bin_need(node->v.p[0]);
        nr = bin_need(node->v.p[1]);
        if (nl >= 0 && nr >= 2 && nr > nl) {
            t = node->v.p[0];
            node->v.p[0] = node->v.p[1];
            node->v.p[1] = t;
        }
    }

    /*
     * Leaf op computed: compute the right side first, then use the leaf
     * as the source (neg + add for a subtraction).  Loading the leaf
     * first kept it live in D0 across the right side's helper calls,
     * which then needed the stack helpers and push/pop pairs
     * (base - (a + (b - a) * f / step) in Benchwork's ridge()).
     */
    if (bin_leaf(node->v.p[0], size) && !bin_leaf(node->v.p[1], size)) {
        ap2 = gen_expr(node->v.p[1], F_DREG | F_VOL, size);
        make_legal(ap2, F_DREG | F_VOL, size);
        ap1 = gen_expr(node->v.p[0], F_DREG | F_IMMED | F_MEM, size);
        make_legal(ap1, F_DREG | F_IMMED | F_MEM, size);
        validate(ap2);
        if (op == op_sub) {
            gen_code(op_neg, size, ap2, NULL);
            gen_code(op_add, size, ap1, ap2);
        }
        else
            gen_code(op, size, ap1, ap2);
        freeop(ap1);
        make_legal(ap2, flags, size);
        return ap2;
    }

    ap1 = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap1, F_DREG, size);
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED | F_MEM, size);
    /*
     * A local's address is no constant: #off would stay A5-relative
     * after the frame goes (PeepGen opt_omit_frame).  lea it instead.
     */
    if (ap2->mode == am_immed && ap2->offset != NULL
        && ap2->offset->nodetype == en_autocon)
        make_legal(ap2, F_AREG, 4);
    make_legal(ap2, F_DREG | F_IMMED | F_MEM, size);

    if (istemp(ap1)) {
        if (validate_into(ap1, ap2, op)) {
            make_legal(ap2, flags, size);
            return ap2;
        }
        validate(ap1);  /* in case push occurred */
        gen_code(op, size, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }

    if (flags & F_DREG)
        ap3 = temp_data();
    else
        ap3 = temp_addr();

    validate(ap1);      /* in case push occurred */

    gen_code(op_move, size, ap1, ap3);
    gen_code(op, size, ap2, ap3);

    if (istemp(ap2)) {
        gen_code(op_move, size, ap3, ap2);
        freeop(ap3);
        freeop(ap2);
        freeop(ap1);
        ap2 = request_reg(ap2);
        make_legal(ap2, flags, size);
        return ap2;
    }

    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
    ap3 = request_reg(ap3);
    make_legal(ap3, flags, size);
    return ap3;
}

/*
 * 64-bit multiply, divide and remainder: call crt/ac_llmath.s.
 *
 *      pea b ; pea a ; pea r ; jsr .llxxx ; add #12,A7
 *
 * Operands and result are 8-byte memory (hi longword first).  Like the
 * 32-bit .lmuls helpers, these preserve every register, so live
 * temporaries need no flush.
 */
static struct amode *
gen_llhelper(node, flags, name)
    struct enode   *node;
    int             flags;
    char           *name;
{
    struct amode   *ap1, *ap2, *res;

    if (node == NULL)
        return NULL;
    ap1 = gen_expr(node->v.p[0], F_ALL | F_IMMED | F_MEM, 8);
    ap2 = gen_expr(node->v.p[1], F_ALL | F_IMMED | F_MEM, 8);
    ap1 = ll_to_mem(ap1);
    ap2 = ll_to_mem(ap2);
    validate(ap1);
    validate(ap2);

    lc_auto += 8;
    res = make_autocon(-lc_auto);
    gen_code(op_pea, 0, ap2, NULL);
    gen_code(op_pea, 0, ap1, NULL);
    gen_code(op_pea, 0, copy_addr(res), NULL);
    freeop(ap1);
    freeop(ap2);
    call_library(name);
    gen_code(op_add, 4, make_immed(12L), makeareg(am_xpc));

    if (flags & F_MEM || flags & F_ALL)
        return res;
    make_legal(res, flags, 8);
    return res;
}

/*
 * en_clll (signed) / en_cull (unsigned): 32-bit value -> 8-byte slot.
 * Narrow sources arrive already widened to 32 bits (en_cbl / en_cwl).
 * Signed high longword without a branch:
 *      add.l  Dn,Dn            ; X = sign bit
 *      subx.l Dn,Dn            ; Dn = 0 - X = 0 or -1
 */
static struct amode *
gen_llwiden(node, flags)
    struct enode   *node;
    int             flags;
{
    struct amode   *ap, *ap2, *res;

    if (node == NULL)
        return NULL;
    /* a frame address is not an immediate: it needs a lea */
    ap = gen_expr(node->v.p[0], node->v.p[0]->nodetype == en_autocon
                  ? F_AREG : F_DREG | F_IMMED | F_MEM, 4);
    validate(ap);
    lc_auto += 8;
    res = make_autocon(-lc_auto);
    if (ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_icon) {
        long            v;

        v = ap->offset->v.i;
        gen_code(op_move, 4, make_immed(
                     (node->signedflag && v < 0) ? -1L : 0L), copy_addr(res));
        gen_code(op_move, 4, ap, make_delta(copy_addr(res), 4));
        freeop(ap);
    }
    else {
        gen_code(op_move, 4, ap, make_delta(copy_addr(res), 4));
        if (node->signedflag) {
            /* Never overwrite a register variable: work in a temp. */
            if (ap->mode != am_dreg || !istemp(ap)) {
                ap2 = temp_data();
                gen_code(op_move, 4, ap, ap2);
                freeop(ap);
                ap = ap2;
            }
            gen_code(op_add, 4, ap, ap);
            gen_code(op_subx, 4, ap, ap);
            gen_code(op_move, 4, ap, copy_addr(res));
        }
        else
            gen_code(op_move, 4, make_immed(0L), copy_addr(res));
        freeop(ap);
    }
    if (flags & F_MEM || flags & F_ALL)
        return res;
    make_legal(res, flags, 8);
    return res;
}

/*
 * ---- 64-bit integer (long long) helpers --------------------------------
 *
 * A long long lives in 8 bytes of memory, high longword first.  Operands
 * are reached as memory (or an immediate constant), and results go to a
 * fresh stack slot; work is done in temporary data registers taken from
 * temp_data(), so live temporaries and register variables are left alone.
 * Size 8 alone does not say long long (double is 8 too): is_ll_expr does.
 */
int             natural_size();
static void     ll_cmpjump();

static TYP *
ll_call_type(node)
    struct enode   *node;
{
    TYP            *tp;
    SYM            *sp;

    tp = NULL;
    if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_nacon) {
        sp = gsearch(node->v.p[0]->v.sp);
        if (sp != NULL)
            tp = sp->tp;
    }
    else
        tp = call_noted_type(node->v.p[1]);
    while (tp != NULL && tp->type == bt_pointer)
        tp = tp->btp;
    if (tp != NULL && (tp->type == bt_func || tp->type == bt_ifunc))
        tp = tp->btp;
    return tp;
}

int
is_ll_expr(node)
    struct enode   *node;
{
    TYP            *tp;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        return node->size == 8;
    case en_ll_ref:
    case en_ull_ref:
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
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
        return 1;
    case en_and:
    case en_or:
    case en_xor:
        return is_ll_expr(node->v.p[0]) || is_ll_expr(node->v.p[1]);
    case en_uminus:
    case en_compl:
    case en_lsh:
    case en_rsh:
    case en_assign:
    case en_asadd:
    case en_asuadd:
    case en_assub:
    case en_asusub:
    case en_asmul:
    case en_asumul:
    case en_asdiv:
    case en_asudiv:
    case en_asmod:
    case en_asumod:
    case en_asand:
    case en_asor:
    case en_aseor:
    case en_aslsh:
    case en_asrsh:
    case en_ainc:
    case en_adec:
        return is_ll_expr(node->v.p[0]);
    case en_void:
        return is_ll_expr(node->v.p[1]);
    case en_cond:
        /*
         * c ? a : b is 64-bit if either arm is: a folded constant arm
         * (1ULL << 3) may be a plain en_icon, and checking only the false
         * arm sent mixed arms down the double (.Fl2d) path.
         */
        if (node->v.p[1] != NULL && node->v.p[1]->nodetype == en_void)
            return is_ll_expr(node->v.p[1]->v.p[0])
                || is_ll_expr(node->v.p[1]->v.p[1]);
        return is_ll_expr(node->v.p[1]);
    case en_fcall:
        if (node->size != 8 || FC_ADDR(node))
            return 0;
        tp = ll_call_type(node);
        return tp != NULL
            && (tp->type == bt_longlong || tp->type == bt_ulonglong);
    default:
        break;
    }
    return 0;
}

/* Evaluate a 64-bit operand to memory or an immediate constant. */
static struct amode *
ll_src(node)
    struct enode   *node;
{
    struct amode   *ap;
    struct enode   *ep;
    long            v;

    if (node != NULL && (node->nodetype == en_clll || node->nodetype == en_cull)
        && node->v.p[0] != NULL && node->v.p[0]->nodetype == en_icon) {
        /* a 32-bit constant, widened */
        v = node->v.p[0]->v.i;
        ep = makenode(en_icon, v, NULL);
        ep->v.p[1] = makenode(en_icon, (node->signedflag && v < 0)
                              ? -1L : 0L, NULL);
        ep->signedflag = node->signedflag;
        ep->size = 8;
        ap = make_immed(v);
        ap->offset = ep;
        return ap;
    }
    ap = gen_expr(node, F_ALL | F_IMMED | F_MEM, 8);
    if (ap != NULL && ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_icon)
        return ap;
    return ll_to_mem(ap);
}

/*
 * d8(An,D0.l) as a 64-bit operand: the halves' code (ll_binop) takes
 * D0/D1 as temporaries and would push the index away from under the
 * address.  lea it into an address register first: ap becomes (Am).
 */
void
ll_unindex(ap)
    struct amode   *ap;
{
    struct amode   *an;

    if (ap == NULL || (ap->mode != am_indx2 && ap->mode != am_indx3)
        || (int) ap->sreg > 1)
        return;
    validate(ap);
    an = temp_addr();
    gen_code(op_lea, 0, copy_addr(ap), an);
    freeop(an);
    freeop(ap);
    an = request_reg(an);
    *ap = *an;
    ap->mode = am_ind;
}

/* High and low longword operands of a value ll_src returned. */
static void
ll_parts(ap, hi, lo)
    struct amode   *ap, **hi, **lo;
{
    ll_unindex(ap);
    if (ap->mode == am_immed) {
        *hi = make_immed(llcon_hi(ap->offset));
        *lo = make_immed(llcon_lo(ap->offset));
    }
    else {
        *hi = copy_addr(ap);
        *lo = make_delta(copy_addr(ap), 4);
    }
}

/*
 * switch on a long long (Mbed TLS: switch (exts & (MASK(A) | MASK(B)))
 * with 1ULL << n masks).  Case labels are 32-bit, and switchstmt checked
 * that every case with a low half >= 0 has high half hpos and every one
 * below 0 high half hneg.  Reduce the value to a 32-bit selector in a
 * frame slot: its low half when its high half is the one a case with
 * that low half would have, else 'none' (a value no case has).
 */
struct enode   *
ll_switch_selector(node, hpos, hneg, none)
    struct enode   *node;
    long            hpos, hneg, none;
{
    struct amode   *ap, *hi, *lo, *d0, *d1, *slot;
    struct enode   *ep;
    int             lneg, lok, lbad;

    ap = ll_src(node);
    if (ap == NULL)
        return node;
    ll_parts(ap, &hi, &lo);
    d0 = makedreg(0);
    d1 = makedreg(1);
    lneg = nextlabel++;
    lok = nextlabel++;
    lbad = nextlabel++;
    gen_code(op_move, 4, hi, d1);
    gen_code(op_move, 4, lo, d0);
    gen_code(op_bmi, 0, make_label(lneg), NULL);
    gen_code(op_cmp, 4, d1, make_immed(hpos));
    gen_code(op_beq, 0, make_label(lok), NULL);
    gen_code(op_bra, 0, make_label(lbad), NULL);
    gen_label(lneg);
    gen_code(op_cmp, 4, d1, make_immed(hneg));
    gen_code(op_beq, 0, make_label(lok), NULL);
    gen_label(lbad);
    gen_code(op_move, 4, make_immed(none), d0);
    gen_label(lok);
    lc_auto += 4;
    slot = make_autocon(-lc_auto);
    gen_code(op_move, 4, d0, slot);
    ep = makenode(en_autocon, (long) -lc_auto, NULL);
    ep = makenode(en_l_ref, ep, NULL);
    ep->size = 4;
    return ep;
}

static int
ll_is_zero(ap)
    struct amode   *ap;
{
    return ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_icon && ap->offset->v.i == 0;
}

static struct amode *
ll_newslot()
{
    lc_auto += 8;
    return make_autocon(-lc_auto);
}

static struct amode *
ll_result(res, flags)
    struct amode   *res;
    int             flags;
{
    if (flags & F_MEM || flags & F_ALL)
        return res;
    make_legal(res, flags, 8);
    return res;
}

/*
 * dh:dl = sh:sl op th:tl for add, sub, and, or, eor.  The destination
 * may be one of the sources (op=): each source longword is read before
 * that destination longword is written.
 */
static void
ll_binop(op, dh, dl, sh, sl, th, tl)
    enum e_op       op;
    struct amode   *dh, *dl, *sh, *sl, *th, *tl;
{
    struct amode   *t1, *t2;

    t1 = temp_data();
    if (op == op_add || op == op_sub) {
        t2 = temp_data();
        gen_code(op_move, 4, sl, t1);
        gen_code(op, 4, tl, t1);
        gen_code(op_move, 4, t1, dl);       /* move leaves X alone */
        gen_code(op_move, 4, sh, t1);
        gen_code(op_move, 4, th, t2);
        gen_code(op == op_add ? op_addx : op_subx, 4, t2, t1);
        gen_code(op_move, 4, t1, dh);
        freeop(t2);
        freeop(t1);
        return;
    }
    t2 = NULL;
    if (op == op_eor && (th->mode != am_immed || tl->mode != am_immed))
        t2 = temp_data();               /* eor takes only Dn as source */
    gen_code(op_move, 4, sh, t1);
    if (t2 != NULL && th->mode != am_immed) {
        gen_code(op_move, 4, th, t2);
        gen_code(op, 4, t2, t1);
    }
    else
        gen_code(op, 4, th, t1);
    gen_code(op_move, 4, t1, dh);
    gen_code(op_move, 4, sl, t1);
    if (t2 != NULL && tl->mode != am_immed) {
        gen_code(op_move, 4, tl, t2);
        gen_code(op, 4, t2, t1);
    }
    else
        gen_code(op, 4, tl, t1);
    gen_code(op_move, 4, t1, dl);
    if (t2 != NULL)
        freeop(t2);
    freeop(t1);
}

/*
 * 64-bit add, sub, and, or, eor.
 */
struct amode   *
gen_llbinary(node, flags, size, op)
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *res, *h1, *l1, *h2, *l2;

    (void) size;
    if (node == NULL)
        return NULL;
    ap1 = ll_src(node->v.p[0]);
    ap2 = ll_src(node->v.p[1]);
    validate(ap1);
    validate(ap2);
    ll_parts(ap1, &h1, &l1);
    ll_parts(ap2, &h2, &l2);
    res = ll_newslot();
    ll_binop(op, copy_addr(res), make_delta(copy_addr(res), 4),
             h1, l1, h2, l2);
    freeop(ap2);
    freeop(ap1);
    return ll_result(res, flags);
}

/* 64-bit negate (op_neg) or complement (op_not). */
static struct amode *
gen_llunary(node, flags, op)
    struct enode   *node;
    int             flags;
    enum e_op       op;
{
    struct amode   *ap, *res, *hi, *lo, *t1;

    ap = ll_src(node->v.p[0]);
    validate(ap);
    ll_parts(ap, &hi, &lo);
    res = ll_newslot();
    t1 = temp_data();
    gen_code(op_move, 4, lo, t1);
    gen_code(op, 4, t1, NULL);
    gen_code(op_move, 4, t1, make_delta(copy_addr(res), 4));
    gen_code(op_move, 4, hi, t1);
    gen_code(op == op_neg ? op_negx : op_not, 4, t1, NULL);
    gen_code(op_move, 4, t1, copy_addr(res));
    freeop(t1);
    freeop(ap);
    return ll_result(res, flags);
}

/* Shift data register ap by constant k (0..31). */
static void
ll_shift_k(op, k, ap)
    enum e_op       op;
    long            k;
    struct amode   *ap;
{
    struct amode   *tc;

    if (k == 0)
        return;
    if (k <= MAX_SHIFT) {
        gen_code(op, 4, make_immed(k), ap);
        return;
    }
    tc = temp_data();
    gen_code(op_moveq, 0, make_immed(k), tc);
    gen_code(op, 4, tc, ap);
    freeop(tc);
}

/* The same for 1..31, without a register for the count. */
static void
ll_shift_half(op, k, ap)
    enum e_op       op;
    int             k;
    struct amode   *ap;
{
    if (k >= 16) {
        if (op == op_lsr)
            gen_code(op_clr, 2, ap, NULL);
        gen_code(op_swap, 0, ap, NULL);
        if (op == op_asl)
            gen_code(op_clr, 2, ap, NULL);
        else if (op == op_asr)
            gen_code(op_ext, 4, ap, NULL);
        k -= 16;
    }
    for (; k > 8; k -= 8)
        gen_code(op, 4, make_immed(8L), ap);
    if (k > 0)
        gen_code(op, 4, make_immed((long) k), ap);
}

/* Rotate data register ap right by k (1..31). */
static void
ll_rotate(k, ap)
    int             k;
    struct amode   *ap;
{
    if (k > 8 && k <= 24) {
        gen_code(op_swap, 0, ap, NULL);
        k -= 16;
        if (k < 0)
            k += 32;
    }
    if (k > 0 && k <= 8)
        gen_code(op_ror, 4, make_immed((long) k), ap);
    else if (k > 0)
        gen_code(op_rol, 4, make_immed((long) (32 - k)), ap);
}

/*
 * t1 = the low longword of hi:lo >> k, 0 < k < 32.  Both halves are rotated
 * so that each bit is in place, then merged; t2 is scratch.
 */
static void
ll_funnel(k, hi, lo, t1, t2)
    int             k;
    struct amode   *hi, *lo, *t1, *t2;
{
    gen_code(op_move, 4, hi, t1);
    gen_code(op_move, 4, lo, t2);
    if (k >= 29) {
        for (; k < 32; ++k) {
            gen_code(op_add, 4, t2, t2);
            gen_code(op_addx, 4, t1, t1);
        }
        return;
    }
    ll_rotate(k, t1);
    ll_rotate(k, t2);
    gen_code(op_eor, 4, t1, t2);
    gen_code(op_and, 4, make_immed((1L << (32 - k)) - 1L), t2);
    gen_code(op_eor, 4, t2, t1);
}

/* One-bit steps inline up to this many; longer shifts call the helper. */
#define LL_SHIFT_INLINE 3

/*
 * dst = src shifted by the count node; op is op_asl, op_asr or op_lsr.
 * Constant counts are inline, except 4..31 without optimisation; others call
 * .llshl / .llshr / .llshru (count is taken mod 64, like a 68000 Dn count).
 * dst may equal src.
 */
static void
ll_shift(op, dst, src, cnt)
    enum e_op       op;
    struct amode   *dst, *src;
    struct enode   *cnt;
{
    struct amode   *sh, *sl, *dh, *dl, *t1, *t2, *ap;
    long            k;
    char           *name;

    ll_parts(src, &sh, &sl);
    dh = copy_addr(dst);
    dl = make_delta(copy_addr(dst), 4);
    if (cnt != NULL && cnt->nodetype == en_icon) {
        k = cnt->v.i & 63;
        if (k >= 32) {
            /*
             * Whole-longword move, then shift the survivor by k - 32.
             * Only two data temporaries exist, so ll_shift_k (which may
             * need one for the count) works on t1 alone, and the sign
             * fill comes from t1 afterwards (asr keeps the sign).
             */
            k -= 32;
            t1 = temp_data();
            gen_code(op_move, 4, op == op_asl ? sl : sh, t1);
            ll_shift_k(op, k, t1);
            gen_code(op_move, 4, t1, op == op_asl ? dh : dl);
            if (op == op_asr) {
                gen_code(op_add, 4, t1, t1);    /* X = sign */
                gen_code(op_subx, 4, t1, t1);   /* 0 or -1 */
                gen_code(op_move, 4, t1, dh);
            }
            else
                gen_code(op_move, 4, make_immed(0L),
                         op == op_asl ? dl : dh);
            freeop(t1);
            return;
        }
        if (k <= LL_SHIFT_INLINE) {
            t1 = temp_data();
            t2 = temp_data();
            gen_code(op_move, 4, sh, t1);
            gen_code(op_move, 4, sl, t2);
            for (; k > 0; --k) {
                if (op == op_asl) {
                    gen_code(op_add, 4, t2, t2);
                    gen_code(op_addx, 4, t1, t1);
                }
                else {
                    gen_code(op, 4, make_immed(1L), t1);
                    gen_code(op_roxr, 4, make_immed(1L), t2);
                }
            }
            gen_code(op_move, 4, t1, dh);
            gen_code(op_move, 4, t2, dl);
            freeop(t2);
            freeop(t1);
            return;
        }
        if (Options.Optimize) {
            /* the half that takes bits from both, then the other one */
            t1 = temp_data();
            t2 = temp_data();
            if (op == op_asl)
                ll_funnel((int) (32 - k), sh, sl, t1, t2);
            else
                ll_funnel((int) k, sh, sl, t1, t2);
            gen_code(op_move, 4, t1, op == op_asl ? dh : dl);
            gen_code(op_move, 4, op == op_asl ? sl : sh, t1);
            ll_shift_half(op, (int) k, t1);
            gen_code(op_move, 4, t1, op == op_asl ? dl : dh);
            freeop(t2);
            freeop(t1);
            return;
        }
    }
    name = (op == op_asl) ? ".llshl" : (op == op_asr) ? ".llshr" : ".llshru";
    if (cnt != NULL && cnt->nodetype == en_icon)
        gen_code(op_move, 4, make_immed(cnt->v.i & 63), push);
    else {
        if (cnt != NULL && natural_size(cnt) == 8)
            cnt = makenode(en_llcl, (long) cnt, NULL);
        ap = gen_expr(cnt, F_DREG | F_IMMED | F_MEM, 4);
        make_legal(ap, F_DREG | F_IMMED | F_MEM, 4);
        gen_code(op_move, 4, ap, push);
        freeop(ap);
        validate(src);
        validate(dst);
    }
    if (src->mode == am_immed)
        src = ll_to_mem(src);
    gen_code(op_pea, 0, copy_addr(src), NULL);
    gen_code(op_pea, 0, copy_addr(dst), NULL);
    call_library(name);
    gen_code(op_add, 4, make_immed(12L), makeareg(am_xpc));
}

static struct amode *
gen_llshift(node, flags, op)
    struct enode   *node;
    int             flags;
    enum e_op       op;
{
    struct amode   *ap, *res;

    ap = ll_src(node->v.p[0]);
    validate(ap);
    res = ll_newslot();
    ll_shift(op, res, ap, node->v.p[1]);
    freeop(ap);
    return ll_result(res, flags);
}

/*
 * 64-bit op= on a long long lvalue (+= -= &= |= ^= *= /= %= <<= >>=).
 * The lvalue address is evaluated once; the result is the lvalue.
 */
static struct amode *
gen_llasop(node, flags)
    struct enode   *node;
    int             flags;
{
    struct amode   *ap1, *ap2, *h1, *l1, *h2, *l2;
    char           *name;
    int             is_signed;

    ap1 = gen_expr(node->v.p[0], F_MEM, 8);
    ap1 = ll_to_mem(ap1);
    ll_unindex(ap1);
    is_signed = node->signedflag;
    switch (node->nodetype) {
    case en_aslsh:
    case en_asrsh:
        validate(ap1);
        ll_shift(node->nodetype == en_aslsh ? op_asl
                 : (is_signed ? op_asr : op_lsr), ap1, ap1, node->v.p[1]);
        return ll_result(ap1, flags);
    default:
        break;
    }
    ap2 = ll_src(node->v.p[1]);
    validate(ap1);
    validate(ap2);
    h1 = copy_addr(ap1);
    l1 = make_delta(copy_addr(ap1), 4);
    ll_parts(ap2, &h2, &l2);
    name = NULL;
    switch (node->nodetype) {
    case en_asadd:
    case en_asuadd:
        ll_binop(op_add, h1, l1, h1, l1, h2, l2);
        break;
    case en_assub:
    case en_asusub:
        ll_binop(op_sub, h1, l1, h1, l1, h2, l2);
        break;
    case en_asand:
        ll_binop(op_and, h1, l1, h1, l1, h2, l2);
        break;
    case en_asor:
        ll_binop(op_or, h1, l1, h1, l1, h2, l2);
        break;
    case en_aseor:
        ll_binop(op_eor, h1, l1, h1, l1, h2, l2);
        break;
    case en_asmul:
    case en_asumul:
        name = ".llmul";
        break;
    case en_asdiv:
        name = ".lldivs";
        break;
    case en_asudiv:
        name = ".lldivu";
        break;
    case en_asmod:
        name = ".llmods";
        break;
    default:
        name = ".llmodu";
        break;
    }
    if (name != NULL) {
        if (ap2->mode == am_immed)
            ap2 = ll_to_mem(ap2);
        gen_code(op_pea, 0, copy_addr(ap2), NULL);
        gen_code(op_pea, 0, copy_addr(ap1), NULL);
        gen_code(op_pea, 0, copy_addr(ap1), NULL);
        call_library(name);
        gen_code(op_add, 4, make_immed(12L), makeareg(am_xpc));
    }
    freeop(ap2);
    return ll_result(ap1, flags);
}

/* Is node an op= whose lvalue is a long long? */
static int
is_ll_asop(node)
    struct enode   *node;
{
    switch (node->nodetype) {
    case en_asadd:
    case en_asuadd:
    case en_assub:
    case en_asusub:
    case en_asand:
    case en_asor:
    case en_aseor:
    case en_aslsh:
    case en_asrsh:
    case en_asmul:
    case en_asumul:
    case en_asdiv:
    case en_asudiv:
    case en_asmod:
    case en_asumod:
        return is_ll_expr(node->v.p[0]);
    default:
        break;
    }
    return 0;
}

/* Is node a comparison of two long long values? */
static int
is_llcmp(node)
    struct enode   *node;
{
    switch (node->nodetype) {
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
        return is_ll_expr(node->v.p[0]) || is_ll_expr(node->v.p[1]);
    default:
        break;
    }
    return 0;
}

static enum e_node
ll_cmp_invert(nt)
    enum e_node     nt;
{
    switch (nt) {
    case en_eq:  return en_ne;
    case en_ne:  return en_eq;
    case en_lt:  return en_ge;
    case en_ge:  return en_lt;
    case en_le:  return en_gt;
    case en_gt:  return en_le;
    case en_ult: return en_uge;
    case en_uge: return en_ult;
    case en_ule: return en_ugt;
    default:     return en_ule;      /* en_ugt */
    }
}

/*
 * Jump to label when "p0 nt p1" holds, for 64-bit operands:
 * compare high longwords (signed or unsigned per nt), and only when
 * they are equal compare low longwords unsigned.
 */
static void
ll_cmpjump(node, nt, label)
    struct enode   *node;
    enum e_node     nt;
    int             label;
{
    struct amode   *ap1, *ap2, *h1, *l1, *h2, *l2, *t;
    enum e_op       hi_true, lo_true;
    int             skip;

    ap1 = ll_src(node->v.p[0]);
    ap2 = ll_src(node->v.p[1]);
    validate(ap1);
    validate(ap2);
    ll_parts(ap1, &h1, &l1);
    ll_parts(ap2, &h2, &l2);
    t = temp_data();
    skip = nextlabel++;

    gen_code(op_move, 4, h1, t);
    if (!ll_is_zero(h2))
        gen_code(op_cmp, 4, t, h2);
    switch (nt) {
    case en_eq:
        gen_code(op_bne, 0, make_label(skip), NULL);
        hi_true = op_bra;
        lo_true = op_beq;
        break;
    case en_ne:
        gen_code(op_bne, 0, make_label(label), NULL);
        hi_true = op_bra;
        lo_true = op_bne;
        break;
    case en_lt:  hi_true = op_blt; lo_true = op_bcs; break;
    case en_le:  hi_true = op_blt; lo_true = op_bls; break;
    case en_gt:  hi_true = op_bgt; lo_true = op_bhi; break;
    case en_ge:  hi_true = op_bgt; lo_true = op_bcc; break;
    case en_ult: hi_true = op_bcs; lo_true = op_bcs; break;
    case en_ule: hi_true = op_bcs; lo_true = op_bls; break;
    case en_ugt: hi_true = op_bhi; lo_true = op_bhi; break;
    default:     hi_true = op_bhi; lo_true = op_bcc; break;  /* en_uge */
    }
    if (hi_true != op_bra) {
        gen_code(hi_true, 0, make_label(label), NULL);
        gen_code(op_bne, 0, make_label(skip), NULL);
    }
    gen_code(op_move, 4, l1, t);
    if (!ll_is_zero(l2))
        gen_code(op_cmp, 4, t, l2);     /* else move's N,Z (V=C=0) do */
    gen_code(lo_true, 0, make_label(label), NULL);
    gen_label(skip);
    freeop(t);
    freeop(ap2);
    freeop(ap1);
}

/* Jump to label when a 64-bit value is non-zero (truth) or zero (!truth). */
static void
ll_testjump(node, truth, label)
    struct enode   *node;
    int             truth, label;
{
    struct amode   *ap, *hi, *lo, *t;

    ap = ll_src(node);
    validate(ap);
    ll_parts(ap, &hi, &lo);
    t = temp_data();
    gen_code(op_move, 4, hi, t);
    gen_code(op_or, 4, lo, t);
    gen_code(truth ? op_bne : op_beq, 0, make_label(label), NULL);
    freeop(t);
    freeop(ap);
}

struct amode   *
gen_xbin(node, flags, size, op)

/*
 * generate code to evaluate a restricted binary node and return the
 * addressing mode of the result.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_xbin.\n" );
#endif
        return NULL;
    }

    ap1 = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap1, F_DREG, size);
    ap2 = gen_expr(node->v.p[1], F_DREG, size);
    make_legal(ap2, F_DREG, size);

    if (istemp(ap1)) {
        if (validate_into(ap1, ap2, op)) {
            make_legal(ap2, flags, size);
            return ap2;
        }
        validate(ap1);  /* in case push occurred */
        gen_code(op, size, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }

    /*
     * ap1 a register variable, ap2 in a temporary: eor is commutative,
     * so the result goes in ap2's register.  A third temporary here was
     * pushed over a live one and popped back over the result
     * (gs + (k ^ 5) with k in D4 gave gs + gs).
     */
    if (op == op_eor && istemp(ap2) && ap2->mode == am_dreg) {
        validate(ap2);
        gen_code(op, size, ap1, ap2);
        make_legal(ap2, flags, size);
        return ap2;
    }

    ap3 = temp_data();

    validate(ap1);      /* in case push occurred */

    gen_code(op_move, size, ap1, ap3);
    freeop(ap1);
    gen_code(op, size, ap2, ap3);
    freeop(ap2);
    make_legal(ap3, flags, size);
    return ap3;
}

/*
 * Truncate 64-bit value to low 32 bits (m68k big-endian: word at +4).
 * Used for (long)ll / (unsigned)ll and long-long args to 32-bit params.
 */
struct amode   *
gen_ll_to_l(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap;
    struct amode   *lo;
    struct enode   *ep;
    long            k;

    (void) size;
    if (node == NULL)
        return NULL;

    /*
     * (u32)(x >> k), 32 <= k < 64: the high longword of x shifted by
     * k - 32, not a 64-bit shift into a temporary slot.
     */
    ep = node->v.p[0];
    if (ep != NULL && ep->nodetype == en_rsh && is_ll_expr(ep)
        && ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon
        && ep->v.p[1]->v.i >= 32 && ep->v.p[1]->v.i < 64) {
        k = ep->v.p[1]->v.i - 32;
        ap = ll_src(ep->v.p[0]);
        validate(ap);
        lo = copy_addr(ap);     /* high word: offset 0; has ap's register */
        if (k != 0) {
            make_legal(lo, F_DREG | F_VOL, 4);
            ll_shift_k(ep->signedflag ? op_asr : op_lsr, k, lo);
        }
        make_legal(lo, flags, 4);
        return lo;
    }

    /* (u32)(x >> k), 0 < k < 32: only the low longword is made */
    if (Options.Optimize && ep != NULL && ep->nodetype == en_rsh
        && is_ll_expr(ep) && ep->v.p[1] != NULL
        && ep->v.p[1]->nodetype == en_icon
        && ep->v.p[1]->v.i > 0 && ep->v.p[1]->v.i < 32) {
        struct amode   *hi, *t2;

        k = ep->v.p[1]->v.i;
        ap = ll_src(ep->v.p[0]);
        validate(ap);
        ll_parts(ap, &hi, &lo);
        freeop(ap);
        ap = temp_data();
        t2 = temp_data();
        ll_funnel((int) k, hi, lo, ap, t2);
        freeop(t2);
        make_legal(ap, flags, 4);
        return ap;
    }

    ap = gen_expr(node->v.p[0], F_ALL | F_MEM | F_IMMED, 8);
    ap = ll_to_mem(ap);
    /*
     * lo has ap's register now, and may be returned as memory: freed here,
     * the register was used again for p in p->i = q->ll.
     */
    lo = make_delta(copy_addr(ap), 4);
    make_legal(lo, flags, 4);
    return lo;
}

struct amode   *
gen_shift(node, flags, size, op)

/*
 * generate code to evaluate a shift node and return the address mode of the
 * result.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    struct enode   *ep1;
    long            count;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_shift.\n" );
#endif
        return NULL;
    }

    /*
     * C integer promotions: shifts are at least int-sized.  natural_size
     * of a small en_icon is 1, which made "1U<<31" into asl.b (byte shift
     * by 31 => 0) while "1U<<30" as a (long) cast used asl.l and passed.
     */
    if (size < 4)
        size = 4;

    /*
     * The value is shifted in a temporary: take it now (F_VOL), before
     * the count.  Copying a register variable after the count was
     * evaluated pushed a live temporary and popped it back over the
     * result (u << (y & 31) with u in D7).
     */
    ap1 = gen_expr(node->v.p[0], F_DREG | F_VOL, size);
    make_legal(ap1, F_DREG | F_VOL, size);

    ep1 = node->v.p[1];
    /*
     * 68000 ASL/ASR/LS #imm only allows 1..8.  Larger (or 0) constant
     * counts need a Dn count.  Only D0-D1 are temps: loading the count
     * via gen_expr(icon) can reuse the value's Dn (asl D0,D0 => 0 for
     * 1U<<31).  Allocate the count with temp_data() so the allocator
     * picks the other temp and pushes the value if needed.
     *
     * Do not freeop(makedreg()): orphans have deep==0 and wipe datatbl[0],
     * which hung ac-self compiling Expr.c.
     */
    if (ep1 != NULL && ep1->nodetype == en_icon) {
        count = ep1->v.i;
        if (count < 0)
            count = 0;
        if (count > 31)
            count = 31;
        if (count >= 1 && count <= 8) {
            ap2 = make_immed(count);
            if (istemp(ap1)) {
                validate(ap1);
                gen_code(op, size, ap2, ap1);
                freeop(ap2);
                make_legal(ap1, flags, size);
                return ap1;
            }
            validate(ap1);
            ap3 = temp_data();
            gen_code(op_move, size, ap1, ap3);
            gen_code(op, size, ap2, ap3);
            freeop(ap2);
            freeop(ap1);
            make_legal(ap3, flags, size);
            return ap3;
        }
        /* count 0 or >8: Dn count in a distinct temp from the value */
        validate(ap1);
        if (!istemp(ap1)) {
            ap3 = temp_data();
            gen_code(op_move, size, ap1, ap3);
            freeop(ap1);
            ap1 = ap3;
        }
        /*
         * Counts 16..24 and 31 need no count register: swap moves
         * 16 bits at once, and bit 31 goes through X.  Each is faster
         * than a register shift (8 + 2n cycles on the 68000) and saves
         * the temp, which was often a push and pop.  The last
         * instruction never leaves 32-bit N/Z for peep_tst to reuse.
         */
        if (size == 4 && count == 31 && op != op_asl) {
            gen_code(op_add, 4, ap1, ap1);      /* C = X = bit 31 */
            if (op == op_asr) {
                gen_code(op_subx, 4, ap1, ap1); /* 0 or -1 */
            } else {
                gen_code(op_moveq, 4, make_immed(0L), ap1);
                gen_code(op_addx, 4, ap1, ap1); /* 0 or 1 */
            }
            make_legal(ap1, flags, size);
            return ap1;
        }
        if (size == 4 && count >= 16 && count <= 24) {
            if (op == op_lsr) {
                gen_code(op_clr, 2, ap1, NULL);
                gen_code(op_swap, 0, ap1, NULL);
            } else if (op == op_asr) {
                gen_code(op_swap, 0, ap1, NULL);
                gen_code(op_ext, 4, ap1, NULL);
            } else {
                gen_code(op_swap, 0, ap1, NULL);
                gen_code(op_clr, 2, ap1, NULL);
            }
            if (count > 16)
                gen_code(op, 4, make_immed(count - 16), ap1);
            make_legal(ap1, flags, size);
            return ap1;
        }
        ap2 = temp_data();
        gen_code(op_move, 4, make_immed(count), ap2);
        validate(ap1);
        gen_code(op, size, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }

    ap2 = gen_expr(ep1, F_DREG, 4);
    make_legal(ap2, F_DREG, 4);

    validate(ap1);
    validate(ap2);
    /*
     * If value and count landed in the same temp Dn, move the value to
     * a fresh temp first (temp_data pushes the live count).
     */
    if (ap1->mode == am_dreg && ap2->mode == am_dreg
        && (int) ap1->preg == (int) ap2->preg) {
        ap3 = temp_data();
        gen_code(op_move, size, ap1, ap3);
        freeop(ap1);
        ap1 = ap3;
        validate(ap2);
    }
    if (istemp(ap1)) {
        validate(ap1);
        gen_code(op, size, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    validate(ap2);
    validate(ap1);
    ap3 = temp_data();
    gen_code(op_move, size, ap1, ap3);
    gen_code(op, size, ap2, ap3);
    make_legal(ap3, flags, size);
    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
    ap3 = request_reg(ap3);
    return ap3;
}

void
swap_nodes(node)

/*
 * exchange the two operands in a node.
 */
    struct enode   *node;
{
    struct enode   *temp;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in swap_nodes.\n" );
#endif
        return;
    }
    temp = node->v.p[0];
    node->v.p[0] = node->v.p[1];
    node->v.p[1] = temp;
}

/*
 * 68000 long mul/div.  Never emit 16-bit mulu/divu on C longs.
 * Variable wrap-mul is the four mulu.w digits from .lmulu LMUTough.
 * D2/D3 are reserved by Analyze when this path is live.
 */
static int      am_is_dreg();

static int
lmath_is_pow2(v)
    unsigned long   v;
{
    if (v == 0UL)
        return 0;
    return (v & (v - 1UL)) == 0UL;
}

static int
lmath_log2(v)
    unsigned long   v;
{
    int             n;

    n = 0;
    while (v > 1UL) {
        v >>= 1;
        n++;
    }
    return n;
}

static int
lmath_is_mask(v)
    unsigned long   v;
{
    if (v < 2UL)
        return 0;
    return lmath_is_pow2(v + 1UL);
}

static void
lmath_shift(op, ap, count)
    enum e_op       op;
    struct amode   *ap;
    int             count;
{
    int             n;

    n = count;
    while (n > MAX_SHIFT) {
        gen_code(op, 4, make_immed((long) MAX_SHIFT), ap);
        n -= MAX_SHIFT;
    }
    if (n != 0)
        gen_code(op, 4, make_immed((long) n), ap);
}

static int
lmath_icon(ap, vp)
    struct amode   *ap;
    long           *vp;
{
    if (ap == NULL || ap->mode != am_immed || ap->offset == NULL)
        return 0;
    if (ap->offset->nodetype != en_icon)
        return 0;
    *vp = ap->offset->v.i;
    return 1;
}

static int
lmath_popcount(v)
    unsigned long   v;
{
    int             n;

    n = 0;
    while (v != 0UL) {
        n += (int) (v & 1UL);
        v >>= 1;
    }
    return n;
}

static int
lmath_fill_bits(v, bits, maxb)
    unsigned long   v;
    int            *bits;
    int             maxb;
{
    int             n;
    int             i;

    n = 0;
    i = 0;
    while (v != 0UL) {
        if ((v & 1UL) != 0UL) {
            if (n >= maxb)
                return -1;
            bits[n] = i;
            n++;
        }
        v >>= 1;
        i++;
    }
    return n;
}

/*
 * 2^n - 2^m, e.g. 120 = 128-8.  Cheaper than four set-bit adds.
 */
static int
lmath_diff_pow2(v, pn, pm)
    unsigned long   v;
    int            *pn;
    int            *pm;
{
    unsigned long   t;

    if (v < 2UL || lmath_is_pow2(v))
        return 0;
    t = 1UL;
    while (t < v)
        t <<= 1;
    if (!lmath_is_pow2(t - v))
        return 0;
    *pn = lmath_log2(t);
    *pm = lmath_log2(t - v);
    return 1;
}

static int
lmath_shiftadd_ok(u)
    unsigned long   u;
{
    int             n;
    int             m;

    if (u == 0UL || u == 1UL || u == 10UL)
        return 1;
    if (lmath_is_pow2(u) || lmath_is_mask(u))
        return 1;
    if (u > 1UL && lmath_is_pow2(u - 1UL))
        return 1;
    if (lmath_popcount(u) <= 8)
        return 1;
    if (lmath_diff_pow2(u, &n, &m))
        return 1;
    return 0;
}

/*
 * 68020 muls.l #imm costs ~44 clocks: only shift-add forms of at most
 * three instructions beyond the copy beat it.
 */
static int
lmath_cheap020(c)
    long            c;
{
    unsigned long   u;
    int             n, m;

    u = (unsigned long) (c < 0 ? -c : c);
    return lmath_is_pow2(u) || lmath_is_mask(u)
        || lmath_is_pow2(u - 1UL) || lmath_diff_pow2(u, &n, &m)
        || lmath_popcount(u) <= 3;
}

/*
 * Non-adjacent form of u: digits d[0..n-1] in {-1, 0, 1}, least
 * significant first, d[n-1] == 1.  0 if u is too large (bit 31 set).
 */
static int
lmath_naf(u, d)
    unsigned long   u;
    int            *d;
{
    int             n;

    if (u == 0UL || (u & 0x80000000UL))
        return 0;
    n = 0;
    while (u != 0UL) {
        if (u & 1UL) {
            if ((u & 3UL) == 3UL) {
                d[n] = -1;
                u += 1UL;
            }
            else {
                d[n] = 1;
                u -= 1UL;
            }
        }
        else
            d[n] = 0;
        n++;
        u >>= 1;
    }
    return n;
}

/* instructions to shift left by run (asl #8 at most per instruction) */
static int
lmath_shift_cost(run)
    int             run;
{
    return run <= 0 ? 0 : (run + 7) / 8;
}

static int
lmath_naf_cost(d, n)
    int            *d, n;
{
    int             b, run, c;

    c = 0;
    run = 0;
    for (b = n - 2; b >= 0; b--) {
        run++;
        if (d[b] != 0) {
            c += lmath_shift_cost(run) + 1;
            run = 0;
        }
    }
    return c + lmath_shift_cost(run);
}

static int
lmath_bin_cost(u)
    unsigned long   u;
{
    int             b, run, c;

    c = 0;
    run = 0;
    for (b = lmath_log2(u) - 1; b >= 0; b--) {
        run++;
        if (u & (1UL << b)) {
            c += lmath_shift_cost(run) + 1;
            run = 0;
        }
    }
    return c + lmath_shift_cost(run);
}

/*
 * acc *= u by Horner's rule, acc holding x on entry: for each bit below
 * the top one, shift acc left and add x where the bit is set.  x is only
 * read, so it may be a register variable, a frame slot or an address
 * register.  Signed digits (subtract x) when shorter.
 */
static void
lmath_horner(acc, x, u)
    struct amode   *acc, *x;
    unsigned long   u;
{
    int             b, run;
    int             d[34], nd;

    /*
     * Signed digits (NAF) when that is shorter: x * 255 is
     * acc <<= 8; acc -= x, not seven add/shift pairs.
     */
    nd = lmath_naf(u, d);
    if (nd > 0 && lmath_naf_cost(d, nd) < lmath_bin_cost(u)) {
        run = 0;
        for (b = nd - 2; b >= 0; b--) {
            run++;
            if (d[b] != 0) {
                if (run == 1)
                    gen_code(op_add, 4, acc, acc);
                else
                    lmath_shift(op_asl, acc, run);
                gen_code(d[b] > 0 ? op_add : op_sub, 4, x, acc);
                run = 0;
            }
        }
        if (run == 1)
            gen_code(op_add, 4, acc, acc);
        else if (run > 1)
            lmath_shift(op_asl, acc, run);
        return;
    }

    run = 0;
    for (b = lmath_log2(u) - 1; b >= 0; b--) {
        run++;
        if (u & (1UL << b)) {
            if (run == 1)
                gen_code(op_add, 4, acc, acc);
            else
                lmath_shift(op_asl, acc, run);
            gen_code(op_add, 4, x, acc);
            run = 0;
        }
    }
    if (run == 1)
        gen_code(op_add, 4, acc, acc);
    else if (run > 1)
        lmath_shift(op_asl, acc, run);
}

/* an operand that stays valid, unchanged, while acc is built from it */
static int
lmath_stable_src(ap)
    struct amode   *ap;
{
    if (istemp(ap))
        return 0;
    switch (ap->mode) {
    case am_dreg:
    case am_areg:
        return 1;       /* register variable */
    case am_direct:
        return 1;
    case am_indx:
        return (int) ap->preg == frame_areg();  /* frame slot */
    }
    return 0;
}

static struct amode *
gen_const_mul(ap1, c, flags, size)
    struct amode   *ap1;
    long            c;
    int             flags, size;
{
    struct amode   *ap3;
    struct amode   *src;
    struct amode   *park;
    unsigned long   u;
    int             n;
    int             m;
    int             neg;
    int             nbit;
    int             bits[8];
    int             i;
    int             saved1;
    struct amode   *xsrc;

    (void) flags;
    (void) size;
    park = NULL;
    saved1 = 0;
    neg = 0;
    if (c < 0) {
        neg = 1;
        u = (unsigned long) (-c);
    }
    else
        u = (unsigned long) c;

    if (!lmath_shiftadd_ok(u))
        return NULL;

    xsrc = NULL;
    if (!istemp(ap1)) {
        if (lmath_stable_src(ap1))
            xsrc = ap1;     /* x stays readable where it is */
        ap3 = temp_data();
        gen_code(op_move, 4, ap1, ap3);
        if (xsrc == NULL)
            freeop(ap1);
        ap1 = ap3;
    }

    if (u == 0UL)
        gen_code(op_move, 4, make_immed(0L), ap1);
    else if (u == 1UL)
        ;
    else if (lmath_is_pow2(u))
        lmath_shift(op_asl, ap1, lmath_log2(u));
    else if (xsrc != NULL)
        lmath_horner(ap1, xsrc, u);
    else if (!data_temp_free() && addr_temp_free()) {
        /* x in an address register: add.l An,Dn reads it, no frame */
        ap3 = temp_addr();
        gen_code(op_move, 4, ap1, ap3);
        lmath_horner(ap1, ap3, u);
        freeop(ap3);
    }
    else if (data_temp_free()) {
        /*
         * The other data temporary is free: keep x there and build
         * the product with shifts and adds, no memory traffic.
         *   2^n+1, 2^n-1:  s = x; acc <<= n; acc +/-= s
         *   2^n-2^m:       s = x; acc <<= n; s <<= m; acc -= s
         *   else:          acc = x << b0, then s = x walks up to each
         *                  other set bit (ascending) and is added
         */
        ap3 = temp_data();
        gen_code(op_move, 4, ap1, ap3);
        if (lmath_is_mask(u)) {
            lmath_shift(op_asl, ap1, lmath_log2(u + 1UL));
            gen_code(op_sub, 4, ap3, ap1);
        }
        else if (lmath_is_pow2(u - 1UL)) {
            lmath_shift(op_asl, ap1, lmath_log2(u - 1UL));
            gen_code(op_add, 4, ap3, ap1);
        }
        else if (lmath_diff_pow2(u, &n, &m)) {
            lmath_shift(op_asl, ap1, n);
            lmath_shift(op_asl, ap3, m);
            gen_code(op_sub, 4, ap3, ap1);
        }
        else {
            nbit = lmath_fill_bits(u, bits, 8);     /* ascending */
            lmath_shift(op_asl, ap1, bits[0]);
            m = 0;                                  /* s = x << m */
            for (i = 1; i < nbit; i++) {
                if (bits[i] - m == 1)
                    gen_code(op_add, 4, ap3, ap3);
                else
                    lmath_shift(op_asl, ap3, bits[i] - m);
                m = bits[i];
                gen_code(op_add, 4, ap3, ap1);
            }
        }
        freeop(ap3);
    }
    else {
        /*
         * Original x in a frame slot (not TOS: a later temp_data
         * spill of D1 sat on 0(A7) and *200 became base<<6).
         * Scratch is D1, saved first if the accumulator is not D1.
         */
        lc_auto += 4;
        src = make_autocon(-(long) lc_auto);
        gen_code(op_move, 4, ap1, src);
        /*
         * Scratch is the other of D0/D1.  If acc is D1 (i in D1,
         * base in D0) using D1 as scratch became add.l D1,D1.
         */
        if (am_is_dreg(ap1, 1))
            ap3 = makedreg((enum e_am) 0);
        else
            ap3 = makedreg((enum e_am) 1);
        /*
         * Park scratch in a frame slot.  A raw TOS push stole the
         * allocator's live D0/D1 (divisors, addends) and left
         * moveq #0,D1 values as .ldivs denominators.
         */
        lc_auto += 4;
        park = make_autocon(-(long) lc_auto);
        gen_code(op_move, 4, ap3, park);
        saved1 = 1;
        if (u == 10UL) {
            lmath_shift(op_asl, ap1, 1);
            gen_code(op_move, 4, src, ap3);
            lmath_shift(op_asl, ap3, 3);
            gen_code(op_add, 4, ap3, ap1);
        }
        else if (lmath_is_mask(u)) {
            n = lmath_log2(u + 1UL);
            lmath_shift(op_asl, ap1, n);
            gen_code(op_move, 4, src, ap3);
            gen_code(op_sub, 4, ap3, ap1);
        }
        else if (u > 1UL && lmath_is_pow2(u - 1UL)) {
            n = lmath_log2(u - 1UL);
            lmath_shift(op_asl, ap1, n);
            gen_code(op_move, 4, src, ap3);
            gen_code(op_add, 4, ap3, ap1);
        }
        else if (lmath_diff_pow2(u, &n, &m)) {
            lmath_shift(op_asl, ap1, n);
            gen_code(op_move, 4, src, ap3);
            lmath_shift(op_asl, ap3, m);
            gen_code(op_sub, 4, ap3, ap1);
        }
        else {
            nbit = lmath_fill_bits(u, bits, 8);
            if (nbit < 1) {
                if (saved1)
                    gen_code(op_move, 4, park, ap3);
                return NULL;
            }
            lmath_shift(op_asl, ap1, bits[0]);
            for (i = 1; i < nbit; i++) {
                gen_code(op_move, 4, src, ap3);
                lmath_shift(op_asl, ap3, bits[i]);
                gen_code(op_add, 4, ap3, ap1);
            }
        }
        if (saved1)
            gen_code(op_move, 4, park, ap3);
    }

    if (neg)
        gen_code(op_neg, 4, ap1, NULL);
    return ap1;
}

static void
gen_lmulu_digits()
{
    /*
     * D0 * D1 -> D0 (low 32 of the 64-bit product).  D2/D3 scratch.
     * Same wrap math as crt/ac_lmath.s LMUTough.
     */
    gen_code(op_move, 4, makedreg((enum e_am) 0), makedreg((enum e_am) 2));
    gen_code(op_move, 4, makedreg((enum e_am) 1), makedreg((enum e_am) 3));
    gen_code(op_move, 4, make_immed(0L), makedreg((enum e_am) 0));
    gen_code(op_move, 2, makedreg((enum e_am) 2), makedreg((enum e_am) 0));
    gen_code(op_mulu, 2, makedreg((enum e_am) 3), makedreg((enum e_am) 0));
    gen_code(op_move, 2, makedreg((enum e_am) 2), makedreg((enum e_am) 1));
    gen_code(op_swap, 0, makedreg((enum e_am) 2), NULL);
    gen_code(op_mulu, 2, makedreg((enum e_am) 3), makedreg((enum e_am) 2));
    gen_code(op_swap, 0, makedreg((enum e_am) 3), NULL);
    gen_code(op_mulu, 2, makedreg((enum e_am) 3), makedreg((enum e_am) 1));
    gen_code(op_add, 4, makedreg((enum e_am) 2), makedreg((enum e_am) 1));
    gen_code(op_swap, 0, makedreg((enum e_am) 1), NULL);
    /*
     * Must be clr.w, not move.w #0.  Peep rewrites word move #0,Dn
     * to moveq #0,Dn and wipes the mid product (bits 16-31).
     */
    gen_code(op_clr, 2, makedreg((enum e_am) 1), NULL);
    gen_code(op_add, 4, makedreg((enum e_am) 1), makedreg((enum e_am) 0));
}

static void
gen_lmul_to_d0(ap1, ap2, is_signed)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed;
{
    int             labpos;
    int             labd0;
    int             labd1;

    /*
     * Load operands into D0/D1 without request_data (that leaked
     * stack slots).  D2/D3 are callee-saved and reserved by Analyze.
     */
    if (ap1->mode == am_dreg && (int) ap1->preg == 1
        && ap2->mode == am_dreg && (int) ap2->preg == 0)
        gen_code(op_exg, 4, makedreg((enum e_am) 0),
                 makedreg((enum e_am) 1));
    else if (ap2->mode == am_dreg && (int) ap2->preg == 0) {
        gen_code(op_move, 4, ap2, makedreg((enum e_am) 1));
        if (!(ap1->mode == am_dreg && (int) ap1->preg == 0))
            gen_code(op_move, 4, ap1, makedreg((enum e_am) 0));
    }
    else {
        if (!(ap1->mode == am_dreg && (int) ap1->preg == 0))
            gen_code(op_move, 4, ap1, makedreg((enum e_am) 0));
        if (!(ap2->mode == am_dreg && (int) ap2->preg == 1))
            gen_code(op_move, 4, ap2, makedreg((enum e_am) 1));
    }

    if (is_signed) {
        labpos = nextlabel++;
        labd0 = nextlabel++;
        labd1 = nextlabel++;
        lc_auto += 4;
        /*
         * Sign flag in a frame slot.  TOS eor/tst stole the
         * allocator's live divisor and left 0 for .ldivs.
         */
        gen_code(op_move, 4, makedreg((enum e_am) 0),
                 make_autocon(-(long) lc_auto));
        gen_code(op_eor, 4, makedreg((enum e_am) 1),
                 make_autocon(-(long) lc_auto));
        gen_code(op_tst, 4, makedreg((enum e_am) 0), NULL);
        gen_code(op_bge, 0, make_label(labd0), NULL);
        gen_code(op_neg, 4, makedreg((enum e_am) 0), NULL);
        gen_label(labd0);
        gen_code(op_tst, 4, makedreg((enum e_am) 1), NULL);
        gen_code(op_bge, 0, make_label(labd1), NULL);
        gen_code(op_neg, 4, makedreg((enum e_am) 1), NULL);
        gen_label(labd1);
        gen_lmulu_digits();
        gen_code(op_tst, 4, make_autocon(-(long) lc_auto), NULL);
        gen_code(op_bge, 0, make_label(labpos), NULL);
        gen_code(op_neg, 4, makedreg((enum e_am) 0), NULL);
        gen_label(labpos);
    }
    else
        gen_lmulu_digits();
}

static int
am_is_dreg(ap, r)
    struct amode   *ap;
    int             r;
{
    return ap != NULL && ap->mode == am_dreg && (int) ap->preg == r;
}

extern int      next_data;

/* How many data temporaries (D0/D1) does AP hold? */
static int
data_temps(ap)
    struct amode   *ap;
{
    int             n;

    n = 0;
    if (ap == NULL)
        return 0;
    if (ap->mode == am_dreg && (int) ap->preg <= 1)
        n++;
    if (ap->mode == am_indx2 && (int) ap->sreg <= 1)     /* (An,Dn) */
        n++;
    return n;
}

/* How many address temporaries (A0/A1) does AP hold? */
static int
addr_temps(ap)
    struct amode   *ap;
{
    switch (ap->mode) {
    case am_areg:
    case am_ind:
    case am_ainc:
    case am_adec:
    case am_indx:
    case am_indx2:
    case am_indx3:
        return (int) ap->preg <= 1;
    default:
        return 0;
    }
}

/* Does AP read data register R (as the operand or an index)? */
static int
am_uses_dreg(ap, r)
    struct amode   *ap;
    int             r;
{
    if (ap == NULL)
        return 0;
    if (ap->mode == am_dreg && (int) ap->preg == r)
        return 1;
    if ((ap->mode == am_indx2 || ap->mode == am_indx3) && (int) ap->sreg == r)
        return 1;
    return 0;
}

/*
 * The 8 bytes at AP to D0:D1.  With D0 as the index of d8(An,D0.l) the
 * low half goes first: loading D0 would lose the address of the other.
 */
void
load_pair(ap)
    struct amode   *ap;
{
    struct amode   *lo;

    lo = make_delta(copy_addr(ap), 4);
    if (am_uses_dreg(ap, 0)) {
        gen_code(op_move, 4, lo, makedreg((enum e_am) 1));
        gen_code(op_move, 4, copy_addr(ap), makedreg((enum e_am) 0));
        return;
    }
    gen_code(op_move, 4, copy_addr(ap), makedreg((enum e_am) 0));
    gen_code(op_move, 4, lo, makedreg((enum e_am) 1));
}

static void
lmath_load(ap, r)
    struct amode   *ap;
    int             r;
{
    if (!(ap->mode == am_dreg && (int) ap->preg == r))
        gen_code(op_move, 4, ap, makedreg((enum e_am) r));
}

/*
 * Register-ABI helper call (crt/ac_lmath.s .rdivs etc.): AP1 in D0, AP2
 * in D1, result in D0, only D0/D1 changed - no pushes, frame or popped
 * result.  Only when no other data temporary is live (both operands
 * already freed and next_data back to 0), so D0/D1 are ours.  Returns
 * NULL to use the stack helper instead.
 */
static struct amode *
gen_lmath_regcall(ap1, ap2, name)
    struct amode   *ap1;
    struct amode   *ap2;
    char           *name;
{
    char           *rname;
    struct amode   *t1, *t2;

    if (next_data != 0) {
        /*
         * Live temporaries, operands elsewhere: push the live ones
         * (validate pops them later) and still use the register helper.
         * The stack helpers (.lmuls etc.) save and restore registers
         * round every call.
         */
        if (am_uses_dreg(ap1, 0) || am_uses_dreg(ap1, 1)
            || am_uses_dreg(ap2, 0) || am_uses_dreg(ap2, 1))
            return NULL;
        if (!avail_data(0) || !avail_data(1)) {
            t1 = temp_data();
            t2 = temp_data();
            freeop(t2);
            freeop(t1);
        }
        if (!avail_data(0) || !avail_data(1))
            return NULL;
    }
    if (strcmp(name, ".ldivs") == 0)
        rname = ".rdivs";
    else if (strcmp(name, ".ldivu") == 0)
        rname = ".rdivu";
    else if (strcmp(name, ".lmods") == 0)
        rname = ".rmods";
    else if (strcmp(name, ".lmodu") == 0)
        rname = ".rmodu";
    else if (strcmp(name, ".lmuls") == 0)
        rname = ".rmuls";
    else if (strcmp(name, ".lmulu") == 0)
        rname = ".rmulu";
    else
        return NULL;

    if (!am_uses_dreg(ap2, 0)) {
        lmath_load(ap1, 0);
        lmath_load(ap2, 1);
    }
    else if (!am_uses_dreg(ap1, 1)) {
        lmath_load(ap2, 1);
        lmath_load(ap1, 0);
    }
    else if (ap1->mode == am_dreg && ap2->mode == am_dreg)
        gen_code(op_exg, 0, makedreg((enum e_am) 0), makedreg((enum e_am) 1));
    else
        return NULL;
    call_library(rname);
    t1 = temp_data();
    if (!am_is_dreg(t1, 0))
        gen_code(op_move, 4, makedreg((enum e_am) 0), t1);
    return t1;
}

static struct amode *
gen_lmath_helper(ap1, ap2, name)
    struct amode   *ap1;
    struct amode   *ap2;
    char           *name;
{
    struct amode   *ap3;
    struct amode   *slot;

    /*
     * Push divisor, push dividend, jsr.  Result is TOS.
     * temp_data() after jsr can spill a live D0 onto that result;
     * the pop then reads the spill and addq drops the quotient.
     * Pop into a frame slot first (no push), then move.l to a D-reg.
     * Returning the slot made make_legal(..., 1) do move.b of the
     * high byte (15%4 and x%step became 0).
     */
    validate(ap1);
    validate(ap2);
    freeop(ap2);
    freeop(ap1);
    ap3 = gen_lmath_regcall(ap1, ap2, name);
    if (ap3 != NULL)
        return ap3;
    gen_code(op_move, 4, ap2, push);
    gen_code(op_move, 4, ap1, push);
    call_library(name);
    lc_auto += 4;
    slot = make_autocon(-(int) lc_auto);
    gen_code(op_move, 4, pop, slot);
    gen_code(op_add, 4, make_immed((long) 4), makeareg(am_xpc));
    ap3 = temp_data();
    gen_code(op_move, 4, slot, ap3);
    return ap3;
}

/*
 * 32x32 wrap mul in D0 via four mulu.w.  Live D1 often holds an
 * array base (Arr_2_Glob + i*200); digits smash D1, so park it.
 */
static struct amode *
gen_wrap_mul(ap1, ap2, is_signed, flags, size)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed;
    int             flags, size;
{
    struct amode   *ap3;
    struct amode   *slot2;
    struct amode   *slot3;
    int             spill_d1;

    /*
     * Operands the only live data temporaries: .rmulu in D0/D1 (no
     * D2/D3 frame saves, 16-bit fast path, no sign fix-up - the low 32
     * bits of a product do not depend on signedness).
     */
    if (next_data == data_temps(ap1) + data_temps(ap2)) {
        validate(ap1);
        validate(ap2);
        freeop(ap2);
        freeop(ap1);
        if (next_data == 0) {
            ap3 = gen_lmath_regcall(ap1, ap2, ".lmulu");
            if (ap3 != NULL) {
                make_legal(ap3, flags, size);
                return ap3;
            }
        }
        /* not reached in practice: fall back to the stack helper */
        gen_code(op_move, 4, ap2, push);
        gen_code(op_move, 4, ap1, push);
        call_library(".lmulu");
        lc_auto += 4;
        slot2 = make_autocon(-(int) lc_auto);
        gen_code(op_move, 4, pop, slot2);
        gen_code(op_add, 4, make_immed((long) 4), makeareg(am_xpc));
        ap3 = temp_data();
        gen_code(op_move, 4, slot2, ap3);
        make_legal(ap3, flags, size);
        return ap3;
    }
    /*
     * Live D0: HEAD helper, not a steal onto A7.
     */
    if (!am_is_dreg(ap1, 0) && !am_is_dreg(ap2, 0) && !avail_data(0))
        return gen_lmath_helper(ap1, ap2, is_signed ? ".lmuls" : ".lmulu");
    spill_d1 = 0;
    if (!am_is_dreg(ap1, 1) && !am_is_dreg(ap2, 1) && !avail_data(1)) {
        lc_auto += 4;
        gen_code(op_move, 4, makedreg((enum e_am) 1),
                 make_autocon(-(long) lc_auto));
        spill_d1 = (int) lc_auto;
    }
    /*
     * Digit mul smashes D2/D3.  CSE lives in D3-D7, so park both.
     */
    lc_auto += 4;
    slot2 = make_autocon(-(long) lc_auto);
    gen_code(op_move, 4, makedreg((enum e_am) 2), slot2);
    lc_auto += 4;
    slot3 = make_autocon(-(long) lc_auto);
    gen_code(op_move, 4, makedreg((enum e_am) 3), slot3);
    gen_lmul_to_d0(ap1, ap2, is_signed);
    gen_code(op_move, 4, slot3, makedreg((enum e_am) 3));
    gen_code(op_move, 4, slot2, makedreg((enum e_am) 2));
    freeop(ap2);
    freeop(ap1);
    if (spill_d1) {
        gen_code(op_exg, 4, makedreg((enum e_am) 0),
                 makedreg((enum e_am) 1));
        gen_code(op_move, 4, make_autocon(-(long) spill_d1),
                 makedreg((enum e_am) 0));
        gen_code(op_exg, 4, makedreg((enum e_am) 0),
                 makedreg((enum e_am) 1));
    }
    ap3 = temp_data();
    if (!(ap3->mode == am_dreg && (int) ap3->preg == 0)) {
        if (spill_d1 && ap3->mode == am_dreg && (int) ap3->preg == 1) {
            lc_auto += 4;
            ap3 = make_autocon(-(long) lc_auto);
            gen_code(op_move, 4, makedreg((enum e_am) 0), ap3);
        }
        else
            gen_code(op_move, 4, makedreg((enum e_am) 0), ap3);
    }
    make_legal(ap3, flags, size);
    return ap3;
}

static struct amode *
gen_divu_255(apn, flags, size)
    struct amode   *apn;
    int             flags, size;
{
    struct amode   *slot;
    struct amode   *apq;
    struct amode   *apt;
    int             lab;

    (void) flags;
    (void) size;
    /*
     * Unsigned n/255 by add-shift plus remainder correction.
     * Only D0/D1 temps; n lives in a frame slot.
     */
    lc_auto += 4;
    slot = make_autocon(-lc_auto);
    gen_code(op_move, 4, apn, slot);
    freeop(apn);

    apq = temp_data();
    apt = temp_data();
    gen_code(op_move, 4, slot, apq);
    lmath_shift(op_lsr, apq, 8);
    gen_code(op_move, 4, slot, apt);
    lmath_shift(op_lsr, apt, 16);
    gen_code(op_add, 4, apt, apq);
    gen_code(op_move, 4, slot, apt);
    lmath_shift(op_lsr, apt, 24);
    gen_code(op_add, 4, apt, apq);

    /* r = n - q*255; q += r >> 8.  q*255 parked on the stack. */
    gen_code(op_move, 4, apq, apt);
    lmath_shift(op_asl, apt, 8);
    gen_code(op_sub, 4, apq, apt);
    gen_code(op_move, 4, apt, push);
    gen_code(op_move, 4, slot, apt);
    gen_code(op_sub, 4, pop, apt);
    lmath_shift(op_lsr, apt, 8);
    gen_code(op_add, 4, apt, apq);

    /* if (n - q*255 >= 255) q++ */
    gen_code(op_move, 4, apq, apt);
    lmath_shift(op_asl, apt, 8);
    gen_code(op_sub, 4, apq, apt);
    gen_code(op_move, 4, apt, push);
    gen_code(op_move, 4, slot, apt);
    gen_code(op_sub, 4, pop, apt);
    lab = nextlabel++;
    /* gen_code cmp args are swapped on output: this prints cmp.l #255,Dn */
    gen_code(op_cmp, 4, apt, make_immed(255L));
    gen_code(op_bcs, 0, make_label(lab), NULL);
    gen_code(op_add, 4, make_immed(1L), apq);
    gen_label(lab);

    freeop(apt);
    return apq;
}

/*
 * 68020+ (-cpu=68020 and up): 32-bit muls.l/mulu.l, divs.l/divu.l and,
 * for remainders, divsl.l/divul.l <ea>,Dr:Dq.  The newer A68k (4.x)
 * assembles these; the output starts with MACHINE 680x0.
 */
static int
cpu020()
{
    return OPT_REF(OPT_OFF_Cpu020) >= 68020;
}

/* The value of ap in a temporary data register (never a register var). */
static struct amode *
cpu020_dtemp(ap)
    struct amode   *ap;
{
    struct amode   *t;

    if (ap->mode == am_dreg && (int) ap->preg <= 1)
        return ap;
    t = temp_data();
    gen_code(op_move, 4, ap, t);
    freeop(ap);
    return t;
}

/* ap refers to a temporary register (as the value, base or index) */
static int
amode_has_temp(ap)
    struct amode   *ap;
{
    switch (ap->mode) {
    case am_dreg:
    case am_areg:
        return istemp(ap);
    case am_ind:
    case am_ainc:
    case am_adec:
    case am_indx:
        return (int) ap->preg <= 1;
    case am_indx2:
    case am_indx3:
        return (int) ap->preg <= 1 || (int) ap->sreg <= 1;
    default:
        return 0;
    }
}

static struct amode *
gen_cpu020_mul(ap1, ap2, is_signed, flags, size)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed;
    int             flags, size;
{
    make_legal(ap2, F_DREG | F_MEM | F_IMMED, 4);
    /*
     * ap1 not a data temporary, ap2 memory through a temporary (B[0] as
     * 0(A3,D1.l)): copying ap1 into a new temporary pushed the older live
     * one (D0), freeing ap2's older temporary first broke LIFO order and
     * the pop overwrote the product (Mbed TLS montmul (T[0] + u0*B[0])).
     * Load ap2 into a data temporary (reusing its registers) and multiply
     * into it below.
     */
    if (!(ap1->mode == am_dreg && istemp(ap1))
        && !(ap2->mode == am_dreg && istemp(ap2)) && amode_has_temp(ap2))
        make_legal(ap2, F_DREG | F_VOL, 4);
    /*
     * ap2 in a data temporary, ap1 not (a register variable, memory or
     * a constant): multiply into ap2 (commutative).  Copying ap1 into a
     * temporary allocated after ap2 pushed a live value and its pop then
     * overwrote the product.
     */
    if (!(ap1->mode == am_dreg && istemp(ap1)) && ap1->mode != am_areg
        && ap2->mode == am_dreg && istemp(ap2)) {
        validate(ap2);
        gen_code(is_signed ? op_muls : op_mulu, 4, ap1, ap2);
        freeop(ap1);    /* (A0) etc.: its address temporary */
        make_legal(ap2, flags, size);
        return ap2;
    }
    ap1 = cpu020_dtemp(ap1);
    validate(ap2);
    validate(ap1);
    gen_code(is_signed ? op_muls : op_mulu, 4, ap2, ap1);
    freeop(ap2);
    make_legal(ap1, flags, size);
    return ap1;
}

/* a widening of a 32-bit value to long long, with the given signedness */
static int
ll_widen32(node, is_signed)
    struct enode   *node;
    int             is_signed;
{
    if (node == NULL
        || (node->nodetype != en_clll && node->nodetype != en_cull))
        return 0;
    return (node->signedflag != 0) == (is_signed != 0);
}

/*
 * (long long)a * (long long)b, both widened from 32 bits: one
 * mulu.l/muls.l <ea>,Dh:Dl on the 68020+ instead of jsr .llmul (the
 * Mbed TLS bignum inner loop).  b is evaluated first and, when it
 * needs a temporary, parked in the result's low longword, so only a's
 * temporary and the high-half temporary are live (in LIFO order) at the
 * multiply.
 */
/*
 * gen_assign: r = (u64)a * b with r a plain local - the multiply stores
 * its D1:D0 pair into r instead of a temporary slot that is then copied.
 */
static struct enode *mul64_node = NULL;
static struct amode *mul64_dest = NULL;

static struct amode *
gen_cpu020_mul64(node, flags)
    struct enode   *node;
    int             flags;
{
    struct enode   *a, *b;
    struct amode   *ap1, *ap2, *hi, *pair, *res, *dest;
    int             sgn;

    /* the destination gen_assign offered for exactly this node */
    dest = (node != NULL && node == mul64_node) ? mul64_dest : NULL;
    mul64_node = NULL;
    mul64_dest = NULL;
    if (!cpu020() || node == NULL)
        return NULL;
    a = node->v.p[0];
    b = node->v.p[1];
    if (a == NULL || b == NULL)
        return NULL;
    sgn = a->signedflag != 0;
    if (!ll_widen32(a, sgn) || !ll_widen32(b, sgn))
        return NULL;
    if (dest != NULL)
        res = dest;     /* r = (u64)a * b: the product goes straight to r */
    else {
        lc_auto += 8;
        res = make_autocon(-lc_auto);
    }
    ap2 = gen_expr(b->v.p[0], F_DREG | F_MEM | F_IMMED, 4);
    validate(ap2);
    if (amode_has_temp(ap2)) {
        struct amode   *spill;

        /* never park b in dest: a may still read it */
        if (dest != NULL) {
            lc_auto += 4;
            spill = make_autocon(-lc_auto);
        }
        else
            spill = make_delta(copy_addr(res), 4);
        gen_code(op_move, 4, ap2, copy_addr(spill));
        freeop(ap2);
        ap2 = spill;
    }
    ap1 = gen_expr(a->v.p[0], F_DREG | F_MEM | F_IMMED, 4);
    ap1 = cpu020_dtemp(ap1);
    hi = temp_data();
    validate(ap1);
    validate(hi);
    pair = (struct amode *) xalloc(sizeof(struct amode));
    pair->mode = am_pair;
    pair->preg = hi->preg;
    pair->sreg = ap1->preg;
    gen_code(sgn ? op_mulsl : op_mulul, 4, ap2, pair);
    gen_code(op_move, 4, hi, copy_addr(res));
    gen_code(op_move, 4, ap1, make_delta(copy_addr(res), 4));
    freeop(hi);
    freeop(ap1);
    freeop(ap2);
    if (flags & F_MEM || flags & F_ALL)
        return res;
    make_legal(res, flags, 8);
    return res;
}

/*
 * Quotient: divs.l <ea>,Dq.  Remainder: divsl.l <ea>,Dr:Dq, with Dr the
 * divisor's own register when that is a temporary (only D0/D1 are), so
 * no third data register is needed.
 */
static struct amode *
gen_cpu020_divmod(ap1, ap2, is_signed, is_mod, flags, size)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed, is_mod;
    int             flags, size;
{
    struct amode   *r, *pair;

    make_legal(ap2, F_DREG | F_MEM | F_IMMED, 4);
    ap1 = cpu020_dtemp(ap1);
    validate(ap2);
    validate(ap1);
    if (!is_mod) {
        gen_code(is_signed ? op_divs : op_divu, 4, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    if (ap2->mode == am_dreg && (int) ap2->preg <= 1) {
        /*
         * Remainder into the divisor's register, then back into the
         * dividend's: ap2 was allocated after ap1, so keeping ap2 and
         * freeing ap1 broke LIFO order and a pending pop overwrote it.
         */
        pair = (struct amode *) xalloc(sizeof(struct amode));
        pair->mode = am_pair;
        pair->preg = ap2->preg;
        pair->sreg = ap1->preg;
        gen_code(is_signed ? op_divsl : op_divul, 4, ap2, pair);
        gen_code(op_move, 4, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    else if (!data_temp_free() && ap1->mode == am_dreg
             && (int) ap1->preg <= 1) {
        /*
         * The other temporary holds a live value (x / 255 + y % 3): a
         * pushed temp_data() came back as that register and its pop then
         * overwrote the remainder.  Park it in a frame slot, use it for
         * the remainder, and return the remainder in the dividend's
         * register.
         */
        struct amode   *other, *slot;

        other = makedreg((enum e_am) (1 - (int) ap1->preg));
        lc_auto += 4;
        slot = make_autocon(-(long) lc_auto);
        gen_code(op_move, 4, other, slot);
        pair = (struct amode *) xalloc(sizeof(struct amode));
        pair->mode = am_pair;
        pair->preg = other->preg;
        pair->sreg = ap1->preg;
        gen_code(is_signed ? op_divsl : op_divul, 4, ap2, pair);
        gen_code(op_move, 4, other, ap1);
        gen_code(op_move, 4, slot, other);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    /*
     * A free temporary for the remainder, moved back into the dividend's
     * register: r is newer than ap1, so returning r and freeing ap1 broke
     * LIFO order and a pending pop overwrote the remainder.
     */
    r = temp_data();
    pair = (struct amode *) xalloc(sizeof(struct amode));
    pair->mode = am_pair;
    pair->preg = r->preg;
    pair->sreg = ap1->preg;
    validate(ap1);
    gen_code(is_signed ? op_divsl : op_divul, 4, ap2, pair);
    gen_code(op_move, 4, r, ap1);
    freeop(r);
    freeop(ap2);
    make_legal(ap1, flags, size);
    return ap1;
}

/* Constant divisors gen_const_div_ok turns into shifts/masks/etc. */
static int
const_div_cheap(c, is_signed)
    long            c;
    int             is_signed;
{
    if (c <= 0)
        return 0;
    if (lmath_is_pow2((unsigned long) c))
        return 1;
    return c == 255L && !is_signed;
}

#define M32(x)  ((x) & 0xFFFFFFFFUL)

/*
 * Magic multiplier for signed n / d, 2 <= d < 2^31 (Hacker's Delight
 * 10-1): q = (mulhs(M, n) [+ n when M < 0]) >> s, plus 1 when n < 0.
 * All arithmetic is kept to 32 bits (long is 64 bits on some hosts).
 */
static void
magic_signed(d, pm, ps)
    unsigned long   d;
    unsigned long  *pm;
    int            *ps;
{
    unsigned long   t, anc, q1, r1, q2, r2, delta;
    int             p;

    t = 0x80000000UL;
    anc = M32(t - 1UL - t % d);
    p = 31;
    q1 = t / anc;
    r1 = M32(t - q1 * anc);
    q2 = t / d;
    r2 = M32(t - q2 * d);
    do {
        p++;
        q1 = M32(2UL * q1);
        r1 = M32(2UL * r1);
        if (r1 >= anc) {
            q1 = M32(q1 + 1UL);
            r1 = M32(r1 - anc);
        }
        q2 = M32(2UL * q2);
        r2 = M32(2UL * r2);
        if (r2 >= d) {
            q2 = M32(q2 + 1UL);
            r2 = M32(r2 - d);
        }
        delta = M32(d - r2);
    } while (q1 < delta || (q1 == delta && r1 == 0UL));
    *pm = M32(q2 + 1UL);
    *ps = p - 32;
}

/*
 * Magic multiplier for unsigned n / d, 3 <= d (Hacker's Delight 10-2).
 * *pa = 0: q = mulhu(M, n) >> s.  *pa = 1 (M needs 33 bits):
 * t = mulhu(M, n); q = (((n - t) >> 1) + t) >> (s - 1).
 */
static void
magic_unsigned(d, pm, ps, pa)
    unsigned long   d;
    unsigned long  *pm;
    int            *ps;
    int            *pa;
{
    unsigned long   nc, q1, r1, q2, r2, delta;
    int             p, a;

    a = 0;
    nc = M32(0xFFFFFFFFUL - M32(0UL - d) % d);
    p = 31;
    q1 = 0x80000000UL / nc;
    r1 = M32(0x80000000UL - q1 * nc);
    q2 = 0x7FFFFFFFUL / d;
    r2 = M32(0x7FFFFFFFUL - q2 * d);
    do {
        p++;
        if (r1 >= M32(nc - r1)) {
            q1 = M32(2UL * q1 + 1UL);
            r1 = M32(2UL * r1 - nc);
        }
        else {
            q1 = M32(2UL * q1);
            r1 = M32(2UL * r1);
        }
        if (M32(r2 + 1UL) >= M32(d - r2)) {
            if (q2 >= 0x7FFFFFFFUL)
                a = 1;
            q2 = M32(2UL * q2 + 1UL);
            r2 = M32(2UL * r2 + 1UL - d);
        }
        else {
            if (q2 >= 0x80000000UL)
                a = 1;
            q2 = M32(2UL * q2);
            r2 = M32(2UL * r2 + 1UL);
        }
        delta = M32(d - 1UL - r2);
    } while (p < 64 && (q1 < delta || (q1 == delta && r1 == 0UL)));
    *pm = M32(q2 + 1UL);
    *ps = p - 32;
    *pa = a;
}

/* a 32-bit pattern as the long make_immed wants */
static long
imm32(u)
    unsigned long   u;
{
    u = M32(u);
    return (u & 0x80000000UL) ? -(long) (~u & 0xFFFFFFFFUL) - 1L : (long) u;
}

/*
 * 68020: n / d and n % d by a constant d >= 3 (not a power of two) with
 * the 64-bit mulu.l / muls.l: about 45 cycles instead of divs.l's 90.
 * n is kept in a frame slot for the correction and the remainder; the
 * quotient is built in a second temporary and returned in n's register.
 */
static struct amode *
gen_magic_div(ap1, u, is_mod, is_signed)
    struct amode   *ap1;
    unsigned long   u;
    int             is_mod, is_signed;
{
    struct amode   *hi, *pair, *slot;
    unsigned long   m;
    int             s, a;

    ap1 = cpu020_dtemp(ap1);
    lc_auto += 4;
    slot = make_autocon(-lc_auto);
    gen_code(op_move, 4, ap1, slot);
    hi = temp_data();
    validate(ap1);
    pair = (struct amode *) xalloc(sizeof(struct amode));
    pair->mode = am_pair;
    pair->preg = hi->preg;
    pair->sreg = ap1->preg;
    if (is_signed) {
        magic_signed(u, &m, &s);
        gen_code(op_mulsl, 4, make_immed(imm32(m)), pair);
        if (m & 0x80000000UL)
            gen_code(op_add, 4, copy_addr(slot), hi);
        if (s > 0)
            lmath_shift(op_asr, hi, s);
        /* + 1 when n < 0: -(n < 0) from add / subx, then subtract it */
        gen_code(op_move, 4, copy_addr(slot), ap1);
        gen_code(op_add, 4, ap1, ap1);
        gen_code(op_subx, 4, ap1, ap1);
        gen_code(op_sub, 4, ap1, hi);
    }
    else {
        magic_unsigned(u, &m, &s, &a);
        gen_code(op_mulul, 4, make_immed(imm32(m)), pair);
        if (a) {
            gen_code(op_move, 4, copy_addr(slot), ap1);
            gen_code(op_sub, 4, hi, ap1);
            lmath_shift(op_lsr, ap1, 1);
            gen_code(op_add, 4, ap1, hi);
            if (s > 1)
                lmath_shift(op_lsr, hi, s - 1);
        }
        else if (s > 0)
            lmath_shift(op_lsr, hi, s);
    }
    if (is_mod) {
        /* r = n - q * d */
        gen_code(op_muls, 4, make_immed(imm32(u)), hi);
        gen_code(op_move, 4, copy_addr(slot), ap1);
        gen_code(op_sub, 4, hi, ap1);
    }
    else
        gen_code(op_move, 4, hi, ap1);
    freeop(hi);
    return ap1;
}

static int
gen_const_div_ok(ap1, c, is_mod, is_signed, pap)
    struct amode   *ap1;
    long            c;
    int             is_mod;
    int             is_signed;
    struct amode  **pap;
{
    struct amode   *apq;
    struct amode   *apt;
    unsigned long   u;
    int             lab1, lab2;

    if (c == 0)
        return 0;
    if (c < 0)
        return 0;
    u = (unsigned long) c;

    if (lmath_is_pow2(u)) {
        if (!istemp(ap1)) {
            apt = temp_data();
            gen_code(op_move, 4, ap1, apt);
            freeop(ap1);
            ap1 = apt;
        }
        if (!is_signed) {
            if (is_mod)
                gen_code(op_and, 4, make_immed((long) (u - 1UL)), ap1);
            else
                lmath_shift(op_lsr, ap1, lmath_log2(u));
            *pap = ap1;
            return 1;
        }
        /*
         * Signed: C truncates toward zero, asr toward minus infinity,
         * and the remainder takes the dividend's sign.
         *   q:  tst  bpl 1f  add #u-1  1: asr #k
         *   r:  tst  bmi 1f  and #u-1  bra 2f  1: neg  and #u-1  neg  2:
         * (-2^31 % u: neg leaves it alone and the and clears it: 0.)
         */
        lab1 = nextlabel++;
        gen_code(op_tst, 4, ap1, NULL);
        if (is_mod) {
            lab2 = nextlabel++;
            gen_code(op_bmi, 0, make_label(lab1), NULL);
            gen_code(op_and, 4, make_immed((long) (u - 1UL)), ap1);
            gen_code(op_bra, 0, make_label(lab2), NULL);
            gen_label(lab1);
            gen_code(op_neg, 4, ap1, NULL);
            gen_code(op_and, 4, make_immed((long) (u - 1UL)), ap1);
            gen_code(op_neg, 4, ap1, NULL);
            gen_label(lab2);
        }
        else {
            gen_code(op_bpl, 0, make_label(lab1), NULL);
            gen_code(op_add, 4, make_immed((long) (u - 1UL)), ap1);
            gen_label(lab1);
            lmath_shift(op_asr, ap1, lmath_log2(u));
        }
        *pap = ap1;
        return 1;
    }

    if (cpu020() && u >= 3UL && u <= 0x7FFFFFFFUL) {
        *pap = gen_magic_div(ap1, u, is_mod, is_signed);
        return 1;
    }

    if (u == 255UL && !is_signed) {
        if (is_mod) {
            lc_auto += 4;
            apt = make_autocon(-lc_auto);
            gen_code(op_move, 4, ap1, apt);
            apq = gen_divu_255(ap1, F_DREG, 4);
            ap1 = temp_data();
            gen_code(op_move, 4, apq, ap1);
            lmath_shift(op_asl, ap1, 8);
            gen_code(op_sub, 4, apq, ap1);
            freeop(apq);
            apq = temp_data();
            gen_code(op_move, 4, apt, apq);
            gen_code(op_sub, 4, ap1, apq);
            freeop(ap1);
            *pap = apq;
            return 1;
        }
        *pap = gen_divu_255(ap1, F_DREG, 4);
        return 1;
    }

    /*
     * 68000, divisor up to 16 bits: divs.w / divu.w #c divides any 32-bit
     * dividend whose quotient fits in 16 bits, in one instruction instead
     * of a helper call.  On overflow the 68000 sets V and leaves the
     * dividend alone, so that rare case pushes it and calls the stack
     * helper, which preserves every register.  The remainder is the high
     * word, with the dividend's sign as C wants.
     */
    if (!cpu020() && u >= 2UL && u <= (is_signed ? 32767UL : 65535UL)) {
        if (ap1->mode != am_dreg || !istemp(ap1)) {
            apt = temp_data();
            gen_code(op_move, 4, ap1, apt);
            freeop(ap1);
            ap1 = apt;
        }
        lab1 = nextlabel++;
        lab2 = nextlabel++;
        gen_code(is_signed ? op_divs : op_divu, 2, make_immed(c), ap1);
        gen_code(op_bvs, 0, make_label(lab1), NULL);
        if (is_mod)
            gen_code(op_swap, 0, ap1, NULL);
        if (is_signed)
            gen_code(op_ext, 4, ap1, NULL);
        else
            gen_code(op_and, 4, make_immed(0xFFFFL), ap1);
        gen_code(op_bra, 0, make_label(lab2), NULL);
        gen_label(lab1);
        gen_code(op_move, 4, make_immed(c), push);
        gen_code(op_move, 4, ap1, push);
        call_library(is_mod ? (is_signed ? ".lmods" : ".lmodu")
                     : (is_signed ? ".ldivs" : ".ldivu"));
        gen_code(op_move, 4, pop, ap1);
        gen_code(op_add, 4, make_immed(4L), makeareg(am_xpc));
        gen_label(lab2);
        *pap = ap1;
        return 1;
    }

    return 0;
}

struct amode   *
gen_modiv(node, flags, size, op )

/*
 * generate code to evaluate a mod operator or a divide operator.
 * Never 16-bit divu/divs on C longs (guru when the quotient > 65535).
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    long            c;
    int             is_mod;
    int             is_signed;
    char           *name;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_modiv.\n" );
#endif
        return NULL;
    }

    is_mod = (op == op_mods || op == op_modu);
    is_signed = (op == op_divs || op == op_mods);

    /*
     * 68020 divides in place: take the dividend into a temporary before
     * the divisor, so the temporaries are freed in order.
     */
    if (cpu020()) {
        ap1 = gen_expr(node->v.p[0], F_DREG | F_VOL, 4);
        make_legal(ap1, F_DREG | F_VOL, 4);
    }
    else
        ap1 = gen_expr(node->v.p[0], F_ALL, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap1);

    if (lmath_icon(ap2, &c)
        && gen_const_div_ok(ap1, c, is_mod, is_signed, &ap3)) {
        freeop(ap2);
        make_legal(ap3, flags, size);
        return ap3;
    }
    if (cpu020())
        return gen_cpu020_divmod(ap1, ap2, is_signed, is_mod, flags, size);

    switch (op) {
    case op_mods:
        name = ".lmods";
        break;
    case op_modu:
        name = ".lmodu";
        break;
    case op_divs:
        name = ".ldivs";
        break;
    default:
        name = ".ldivu";
        break;
    }
    ap3 = gen_lmath_helper(ap1, ap2, name);
    make_legal(ap3, flags, size);
    return ap3;
}

/*
 * The range of a 32-bit integer expression, when its form bounds it:
 * 1 with [*lo, *hi], else 0.  Bounds stay within +-2^30 so the sums
 * below cannot overflow a long.
 */
#define RANGE_LIM 0x40000000L

static int
expr_range(node, lo, hi)
    struct enode   *node;
    long           *lo, *hi;
{
    long            a, b, c, d, k;
    struct enode   *r;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        if (node->v.i <= -RANGE_LIM || node->v.i >= RANGE_LIM)
            return 0;
        *lo = *hi = node->v.i;
        return 1;
    case en_b_ref:
        *lo = -128L;
        *hi = 127L;
        return 1;
    case en_ub_ref:
        *lo = 0L;
        *hi = 255L;
        return 1;
    case en_w_ref:
        *lo = -32768L;
        *hi = 32767L;
        return 1;
    case en_uw_ref:
        *lo = 0L;
        *hi = 65535L;
        return 1;
    case en_tempref:    /* a char/short register variable, extended */
        if (node->size == 1) {
            *lo = node->signedflag ? -128L : 0L;
            *hi = node->signedflag ? 127L : 255L;
            return 1;
        }
        if (node->size == 2) {
            *lo = node->signedflag ? -32768L : 0L;
            *hi = node->signedflag ? 32767L : 65535L;
            return 1;
        }
        return 0;
    case en_cbl:
        *lo = node->signedflag ? -128L : 0L;
        *hi = node->signedflag ? 127L : 255L;
        return 1;
    case en_cwl:
        *lo = node->signedflag ? -32768L : 0L;
        *hi = node->signedflag ? 32767L : 65535L;
        return 1;
    case en_and:
        r = node->v.p[1];
        if (r->nodetype != en_icon) {
            r = node->v.p[0];
            if (r->nodetype != en_icon)
                return 0;
        }
        if (r->v.i < 0L || r->v.i >= RANGE_LIM)
            return 0;
        *lo = 0;
        *hi = r->v.i;
        return 1;
    case en_mod: case en_umod:
        r = node->v.p[1];
        if (r->nodetype != en_icon || r->v.i <= 0L || r->v.i >= RANGE_LIM)
            return 0;
        *hi = r->v.i - 1;
        *lo = node->nodetype == en_umod
            || (expr_range(node->v.p[0], &a, &b) && a >= 0) ? 0L : -*hi;
        return 1;
    case en_div: case en_udiv:
        r = node->v.p[1];
        if (r->nodetype != en_icon || r->v.i <= 0L
            || !expr_range(node->v.p[0], &a, &b)
            || (node->nodetype == en_udiv && a < 0))
            return 0;
        *lo = a / r->v.i;
        *hi = b / r->v.i;
        return 1;
    case en_rsh:
        r = node->v.p[1];
        if (r->nodetype != en_icon || r->v.i < 0L || r->v.i > 31L)
            return 0;
        k = r->v.i;
        if (expr_range(node->v.p[0], &a, &b) && a >= 0) {
            *lo = a >> k;
            *hi = b >> k;
            return 1;
        }
        if (k < 2)
            return 0;
        if (node->signedflag == 0) {
            *lo = 0;
            *hi = (long) (0xFFFFFFFFUL >> k);
        }
        else {
            *hi = (long) (0x7FFFFFFFUL >> k);
            *lo = -*hi - 1;
        }
        return 1;
    case en_add: case en_sub:
        if (!expr_range(node->v.p[0], &a, &b)
            || !expr_range(node->v.p[1], &c, &d))
            return 0;
        if (node->nodetype == en_add) {
            *lo = a + c;
            *hi = b + d;
        }
        else {
            *lo = a - d;
            *hi = b - c;
        }
        return *lo > -RANGE_LIM && *hi < RANGE_LIM;
    }
    return 0;
}

/*
 * 1 for a signed (muls.w) or 2 for an unsigned (mulu.w) 16x16->32
 * multiply that gives the exact product of the two operands, whose
 * low 32 bits are those of the 32-bit wrapping multiply; else 0.
 */
static int
word_mul_kind(a, b)
    struct enode   *a, *b;
{
    long            alo, ahi, blo, bhi;

    if (!expr_range(a, &alo, &ahi) || !expr_range(b, &blo, &bhi))
        return 0;
    if (alo >= -32768L && ahi <= 32767L && blo >= -32768L && bhi <= 32767L)
        return 1;
    if (alo >= 0L && ahi <= 65535L && blo >= 0L && bhi <= 65535L)
        return 2;
    return 0;
}

/* ap1 * ap2 as muls.w / mulu.w, or NULL to leave it to the 32-bit paths */
static struct amode *
gen_word_mul(ap1, ap2, kind, flags, size)
    struct amode   *ap1, *ap2;
    int             kind, flags, size;
{
    enum e_op       op;
    struct amode   *t;

    if ((ap1->mode != am_dreg && ap1->mode != am_immed)
        || (ap2->mode != am_dreg && ap2->mode != am_immed))
        return NULL;
    op = kind == 1 ? op_muls : op_mulu;
    validate(ap1);
    validate(ap2);
    if (ap1->mode == am_dreg && istemp(ap1)) {
        gen_code(op, 2, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    if (ap2->mode == am_dreg && istemp(ap2)) {
        gen_code(op, 2, ap1, ap2);
        make_legal(ap2, flags, size);
        return ap2;
    }
    t = temp_data();
    gen_code(op_move, 4, ap1, t);
    gen_code(op, 2, ap2, t);
    make_legal(t, flags, size);
    return t;
}

struct amode   *
gen_mul(node, flags, size, op)

/*
 * generate a multiply node.  Always 32x32->32 wrap; never 16-bit mulu.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    long            c;
    int             is_signed;
    char           *name;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_mul.\n" );
#endif
        return NULL;
    }

    is_signed = (op != op_mulu);

    if (node->v.p[0]->nodetype == en_icon)
        swap_nodes(node);

    ap1 = gen_expr(node->v.p[0], F_ALL, 4);
    /*
     * A long held in an address register: mul cannot read An, and a
     * copy taken after ap2's temporary breaks LIFO order.  Copy now.
     */
    if (ap1->mode == am_areg)
        make_legal(ap1, F_DREG | F_VOL, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap1);

    /*
     * *0 / *1 / *-1 never need .lmuls.  data[i] for char* was i*1
     * through the helper on every FNV byte; seq8 passed, 768/2304
     * did not.
     */
    if (lmath_icon(ap2, &c) && (c == 0L || c == 1L || c == -1L)) {
        freeop(ap2);
        if (c == 0L) {
            freeop(ap1);
            ap3 = temp_data();
            gen_code(op_move, 4, make_immed(0L), ap3);
            make_legal(ap3, flags, size);
            return ap3;
        }
        if (c == -1L) {
            if (!istemp(ap1)) {
                ap3 = temp_data();
                gen_code(op_move, 4, ap1, ap3);
                freeop(ap1);
                ap1 = ap3;
            }
            make_legal(ap1, F_DREG, 4);
            gen_code(op_neg, 4, ap1, NULL);
        }
        make_legal(ap1, flags, size);
        return ap1;
    }
    if (lmath_icon(ap2, &c) && c > 0L
        && lmath_is_pow2((unsigned long) c)) {
        /*
         * asl must not land on a live CSE/loop D-reg.  r*512 as
         * asl.l #9,D4 destroyed the loop counter (memcpy ran twice).
         */
        if (!istemp(ap1)) {
            ap3 = temp_data();
            gen_code(op_move, 4, ap1, ap3);
            freeop(ap1);
            ap1 = ap3;
        }
        make_legal(ap1, F_DREG, 4);
        lmath_shift(op_asl, ap1, lmath_log2((unsigned long) c));
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
    }
    /*
     * Const mul by shift-add, signed and unsigned.  t*200 / *3 / *255
     * were jsr .lmuls (slower than HEAD's muls.w).  2654435761 has
     * too many bits and falls through to wrap-mul.
     */
    if (lmath_icon(ap2, &c) && (c > 1L || c < -1L)
        && (!cpu020() || lmath_cheap020(c))) {
        ap3 = gen_const_mul(ap1, c, flags, size);
        if (ap3 != NULL) {
            freeop(ap2);
            make_legal(ap3, flags, size);
            return ap3;
        }
    }

    (void) name;
    {
        int             kind;

        kind = word_mul_kind(node->v.p[0], node->v.p[1]);
        if (kind != 0
            && (ap3 = gen_word_mul(ap1, ap2, kind, flags, size)) != NULL)
            return ap3;
    }
    if (cpu020())
        return gen_cpu020_mul(ap1, ap2, is_signed, flags, size);
    return gen_wrap_mul(ap1, ap2, is_signed, flags, size);
}

struct amode   *
gen_hook(node, flags, size)

/*
 * generate code to evaluate a condition operator node (?:)
 */

    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3;
    int             siz1, siz2;
    int             false_label, end_label;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_hook.\n" );
#endif
        return NULL;
    }

    false_label = nextlabel++;
    end_label = nextlabel++;

    if (is_ll_expr(node)) {
        /* long long: both arms store into one 8-byte slot */
        struct amode   *res, *hi, *lo;

        flush_regs();           /* as below */
        falsejp(node->v.p[0], false_label);
        node = node->v.p[1];
        res = ll_newslot();
        ap1 = ll_src(node->v.p[0]);
        validate(ap1);
        ll_parts(ap1, &hi, &lo);
        gen_code(op_move, 4, hi, copy_addr(res));
        gen_code(op_move, 4, lo, make_delta(copy_addr(res), 4));
        freeop(ap1);
        gen_code(op_bra, 0, make_label(end_label), NULL);
        gen_label(false_label);
        ap2 = ll_src(node->v.p[1]);
        validate(ap2);
        ll_parts(ap2, &hi, &lo);
        gen_code(op_move, 4, hi, copy_addr(res));
        gen_code(op_move, 4, lo, make_delta(copy_addr(res), 4));
        freeop(ap2);
        gen_label(end_label);
        return ll_result(res, flags);
    }

    flags = (flags & (F_AREG | F_DREG));

    /*
     * Push live temporaries now.  An arm that needs more temporaries
     * than are free pushes one, and validate() pops it after the join,
     * so the other arm popped a value it never pushed (fuzz_expr:
     * e + 100 * (b ? b : u) clobbered D3-D7 on return).
     */
    flush_regs();

    falsejp(node->v.p[0], false_label);
    node = node->v.p[1];

    siz1 = natural_size(node->v.p[0]);
    siz2 = natural_size(node->v.p[1]);
    /*
     * fastmem ? MEMF_FAST : MEMF_ANY is two small icons.  Evaluate
     * both arms at the caller's width so AllocVec flags stay long.
     */
    if (size > siz1)
        siz1 = size;
    if (size > siz2)
        siz2 = size;

    if (siz1 == 8 || siz2 == 8) {
        flags = F_FREG;
        size = 8;
    }

    ap1 = gen_expr(node->v.p[0], flags, siz1);
    /*
     * The false arm stores into ap1's register, so it must be a
     * temporary: x ? i : a with i in D3 returned in D3 and overwrote the
     * loop counter i.
     */
    make_legal(ap1, flags == F_FREG ? flags : (flags | F_VOL), size);

    gen_code(op_bra, 0, make_label(end_label), NULL);

    gen_label(false_label);

    freeop(ap1);

    ap2 = gen_expr(node->v.p[1], flags, siz2);
    make_legal(ap2, flags, size);

    if (!equal_address(ap1, ap2)) {
        if (size <= 4)
            gen_code(op_move, size, ap2, ap1);
        else {
            load_pair(ap2);
        }
    }
    freeop(ap2);
    gen_label(end_label);
    ap1 = request_reg(ap1);
    return ap1;
}

static int      lhs_signed();
static void     extend_inplace();

/*
 * The value of an op= node: AP, just stored at SSIZE bytes, as the int it
 * widens to.  (int) (uc += 200) sign-extended, and x = (s <<= 1) took a
 * long at the short's address.
 */
static struct amode *
as_value(ap, lhs, ssize, flags, size)
    struct amode   *ap;
    struct enode   *lhs;
    int             ssize, flags, size;
{
    if (ssize < 4 && size > ssize && !(flags & F_NOVALUE)) {
        make_legal(ap, F_DREG | F_VOL, ssize);
        extend_inplace(ap, ssize, 4, lhs_signed(lhs));
    }
    make_legal(ap, flags, size);
    return ap;
}

struct amode   *
gen_asadd(node, flags, size, op)

/*
 * generate a plus equal or a minus equal node.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2;
    int             ssize;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_asadd.\n" );
#endif
        return NULL;
    }
    ssize = natural_size(node->v.p[0]);
    if (ssize > size)
        size = ssize;
    ap1 = gen_expr(node->v.p[0], F_ALL, ssize);
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED, size);
    make_legal(ap2, F_DREG | F_IMMED, size);
    validate(ap1);
    gen_code(op, ssize, ap2, ap1);
    freeop(ap2);
    return as_value(ap1, node->v.p[0], ssize, flags, size);
}

struct amode   *
gen_aslogic(node, flags, size, op)

/*
 * generate a and equal or a or equal node.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    int             ssize;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_aslogic.\n" );
#endif
        return NULL;
    }
    ssize = natural_size(node->v.p[0]);
    if (ssize > size)
        size = ssize;
    ap1 = gen_expr(node->v.p[0], F_ALL, ssize);
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED, size);
    make_legal(ap2, F_DREG | F_IMMED, size);

    validate(ap1);

    if (ap1->mode != am_areg)
        gen_code(op, ssize, ap2, ap1);
    else {
        ap3 = temp_data();
        gen_code(op_move, 4, ap1, ap3);
        gen_code(op, size, ap2, ap3);
        gen_code(op_move, size, ap3, ap1);
        freeop(ap3);
    }
    freeop(ap2);
    return as_value(ap1, node->v.p[0], ssize, flags, size);
}

/* Is the char/short/long lvalue NODE signed? */
static int
lhs_signed(node)
    struct enode   *node;
{
    switch (node->nodetype) {
    case en_ub_ref:
    case en_uw_ref:
    case en_ul_ref:
        return 0;
    case en_tempref:
        return node->signedflag;
    default:
        return 1;
    }
}

/* Widen register AP from FROM to TO bytes (1, 2 -> 2, 4) in place. */
static void
extend_inplace(ap, from, to, is_signed)
    struct amode   *ap;
    int             from, to, is_signed;
{
    if (from >= to || from >= 4)
        return;
    if (ap->mode == am_areg) {
        if (from == 2 && is_signed)
            return;     /* move.w to An already sign-extended */
        /* An cannot ext/and: go through the stack-free path below */
    }
    if (ap->mode != am_dreg)
        return;
    if (is_signed) {
        if (from == 1)
            gen_code(op_ext, 2, ap, NULL);
        if (to == 4)
            gen_code(op_ext, 4, ap, NULL);
    }
    else
        gen_code(op_and, to, make_immed(from == 1 ? 0xffL : 0xffffL), ap);
}

struct amode   *
gen_asshift(node, flags, size, op)

/*
 * generate shift equals operators.  The left side is shifted as an int
 * (extended from its own width) and stored back at its width: taking
 * it at 4 bytes made `unsigned short m; m >>= 1` shift an extended copy
 * and never store it (lha's output_mask, so its buffer overran).
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    struct enode   *ep1, *lhs;
    int             ssize, is_signed;
    long            count;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_asshift.\n" );
#endif
        return NULL;
    }

    lhs = node->v.p[0];
    ssize = natural_size(lhs);
    if (ssize != 1 && ssize != 2)
        ssize = 4;
    is_signed = lhs_signed(lhs);
    if (size < 4)
        size = 4;

    ap1 = gen_expr(lhs, F_ALL, ssize);
    ap3 = temp_data();
    validate(ap1);
    gen_code(op_move, ssize, ap1, ap3);
    extend_inplace(ap3, ssize, 4, is_signed);

    ep1 = node->v.p[1];
    if (ep1 != NULL && ep1->nodetype == en_icon
        && ep1->v.i >= 1 && ep1->v.i <= 8)
        ap2 = make_immed(ep1->v.i);
    else if (ep1 != NULL && ep1->nodetype == en_icon) {
        count = ep1->v.i;
        if (count > 31)
            count = 31;
        ap2 = temp_data();
        gen_code(op_moveq, 0, make_immed(count), ap2);
    }
    else {
        ap2 = gen_expr(ep1, F_DREG, 4);
        make_legal(ap2, F_DREG, 4);
    }
    validate(ap3);
    gen_code(op, 4, ap2, ap3);
    freeop(ap2);
    validate(ap1);
    gen_code(op_move, ssize, ap3, ap1);
    freeop(ap3);
    return as_value(ap1, lhs, ssize, flags, size);
}

/*
 * A char or short a *= b, a /= b, a %= b: computed as a 32-bit value and
 * stored at a's width.  Taking a at 4 bytes gave an extended copy, which
 * got the result while a kept its old value.
 */
static struct amode *
gen_asnarrow(node, flags, size, op, ssize)
    struct enode   *node;
    int             flags, size, ssize;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    struct enode   *lhs;
    long            c;
    int             is_mod, is_signed;
    char           *name;

    lhs = node->v.p[0];
    is_mod = (op == op_mods || op == op_modu);
    is_signed = (op == op_muls || op == op_divs || op == op_mods);
    if (size < 4)
        size = 4;
    ap1 = gen_expr(lhs, F_ALL, ssize);
    ap3 = temp_data();
    validate(ap1);
    gen_code(op_move, ssize, ap1, ap3);
    extend_inplace(ap3, ssize, 4, lhs_signed(lhs));
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap3);
    if (op == op_muls || op == op_mulu) {
        if (cpu020())
            ap3 = gen_cpu020_mul(ap3, ap2, is_signed, F_DREG, 4);
        else
            ap3 = gen_lmath_helper(ap3, ap2, is_signed ? ".lmuls" : ".lmulu");
    }
    else if (lmath_icon(ap2, &c) && const_div_cheap(c, is_signed)
             && gen_const_div_ok(ap3, c, is_mod, is_signed, &ap2))
        ap3 = ap2;
    else if (cpu020())
        ap3 = gen_cpu020_divmod(ap3, ap2, is_signed, is_mod, F_DREG, 4);
    else {
        name = is_mod ? (is_signed ? ".lmods" : ".lmodu")
            : is_signed ? ".ldivs" : ".ldivu";
        ap3 = gen_lmath_helper(ap3, ap2, name);
    }
    validate(ap1);
    gen_code(op_move, ssize, ap3, ap1);
    freeop(ap3);
    return as_value(ap1, lhs, ssize, flags, size);
}

struct amode   *
gen_asmul(node, flags, size)

/*
 * generate a *= node.
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3, *apt;
    long            c;
    int             is_signed;
    char           *name;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_asmul.\n" );
#endif
        return NULL;
    }

    is_signed = (node->nodetype != en_asumul);
    c = natural_size(node->v.p[0]);
    if (c == 1 || c == 2)
        return gen_asnarrow(node, flags, size,
                            is_signed ? op_muls : op_mulu, (int) c);

    ap1 = gen_expr(node->v.p[0], F_ALL, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap1);

    (void) c;
    if (cpu020()) {
        apt = temp_data();
        gen_code(op_move, 4, ap1, apt);
        ap3 = gen_cpu020_mul(apt, ap2, is_signed, F_DREG, 4);
        validate(ap1);
        gen_code(op_move, 4, ap3, ap1);
        freeop(ap3);
        make_legal(ap1, flags, size);
        return ap1;
    }
    (void) apt;
    name = is_signed ? ".lmuls" : ".lmulu";
    ap3 = gen_lmath_helper(ap1, ap2, name);
    gen_code(op_move, 4, ap3, ap1);
    freeop(ap3);
    return ap1;
}

struct amode   *
gen_asmodiv(node, flags, size, op)

/*
 * generate /= and %= nodes.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap2, *ap3, *apq, *apt;
    long            c;
    int             is_mod;
    int             is_signed;
    char           *name;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_asmodiv.\n" );
#endif
        return NULL;
    }

    c = natural_size(node->v.p[0]);
    if (c == 1 || c == 2)
        return gen_asnarrow(node, flags, size, op, (int) c);

    ap2 = gen_expr(node->v.p[0], F_ALL, 4);
    ap3 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap2);

    is_mod = (op == op_mods || op == op_modu);
    is_signed = (op == op_divs || op == op_mods);
    if ((lmath_icon(ap3, &c) && const_div_cheap(c, is_signed)) || cpu020()) {
        /* lvalue -> temp, divide there, store back */
        apt = temp_data();
        gen_code(op_move, 4, ap2, apt);
        if (lmath_icon(ap3, &c) && const_div_cheap(c, is_signed)) {
            if (!gen_const_div_ok(apt, c, is_mod, is_signed, &apq))
                apq = apt;      /* not reached: const_div_cheap agrees */
            freeop(ap3);
        }
        else
            apq = gen_cpu020_divmod(apt, ap3, is_signed, is_mod,
                                    F_DREG, 4);
        validate(ap2);
        gen_code(op_move, 4, apq, ap2);
        freeop(apq);
        make_legal(ap2, flags, size);
        return ap2;
    }

    switch (op) {
    case op_mods:
        name = ".lmods";
        break;
    case op_modu:
        name = ".lmodu";
        break;
    case op_divs:
        name = ".ldivs";
        break;
    default:
        name = ".ldivu";
        break;
    }
    apq = gen_lmath_helper(ap2, ap3, name);
    gen_code(op_move, 4, apq, ap2);
    freeop(apq);
    make_legal(ap2, flags, size);
    return ap2;
}

/*
 * Structs from this size on are copied by a dbra loop, smaller ones by one
 * move.l (An)+,(An)+ a long.  The loop is three instructions, 8 bytes with
 * its moveq: four moves take the same space and six are 4 bytes longer, in
 * a third of the time.
 */
#define COPY_LOOP_MIN 28

struct amode   *
gen_massign(node, flags, size)

/*
 * generate code for an memory assignment node. It requires that an en_m_ref
 * assignment is passed as the *node parameter.  The value of a structure
 * expression is its address: a = b = c and f(a = b) read the copy there.
 */

    struct enode   *node;
    int             flags, size;
{
    struct enode   *ep1, *ep2;
    struct amode   *ap1, *ap2, *ap3, *ap4, *ap5;
    int             ssize, begin_label, inplace;
    int             novalue, total;

    novalue = (flags & F_NOVALUE) != 0;
    flags = F_ALL;

    ep1 = node->v.p[0];
    ep2 = node->v.p[1];

    ap1 = gen_expr(ep1, flags, 4);
    ap2 = gen_expr(ep2, flags, 4);
    validate(ap2);
    validate(ap1);

    total = ssize = (ep1->v.p[1]->v.i);

    if (ssize > size)
        size = ssize;

    if (ssize <= 4) {
        gen_code(op_move, ssize, ap2, ap1);
        freeop(ap2);
        freeop(ap1);
        if (novalue)
            return request_reg(ap1);
        ap3 = temp_addr();
        gen_code(ap1->mode == am_areg ? op_move : op_lea, 4, ap1, ap3);
        return ap3;
    }

    inplace = 0;
    if ((ap1->mode == am_ind || ap1->mode == am_areg) && (int) ap1->preg <= 1
        && (ap2->mode == am_ind || ap2->mode == am_areg) && (int) ap2->preg <= 1
        && ap1->preg != ap2->preg) {
        /* both addresses already in address temporaries: copy in place */
        inplace = 1;
        ap3 = temp_data();
        ap4 = makeareg(ap2->preg);
        ap5 = makeareg(ap1->preg);
    }
    else if (!amode_has_temp(ap1) && ap1->mode != am_dreg && ap2->mode != am_dreg
        && ap2->mode != am_immed && ap1->mode != am_immed) {
        /*
         * The destination holds no temporary: load both addresses
         * straight into the copy registers (no push / pop round them).
         */
        freeop(ap2);
        ap3 = temp_data();
        ap4 = temp_addr();      /* may reuse ap2's register: read first */
        if (ap2->mode == am_ind) {
            if (ap2->preg != ap4->preg)
                gen_code(op_move, 4, makeareg(ap2->preg), ap4);
        }
        else
            gen_code(ap2->mode == am_areg ? op_move : op_lea, 4, ap2, ap4);
        ap5 = temp_addr();
        gen_code(ap1->mode == am_areg ? op_move : op_lea, 4, ap1, ap5);
        freeop(ap1);
    }
    else {
        /*
         * An outer temporary (s->x in s->x.sar = p->sar = c) that the copy
         * registers will displace goes on the stack now: pushed after these
         * two addresses, it was popped in place of one of them.
         */
        if (!am_uses_dreg(ap1, 0) && !am_uses_dreg(ap1, 1)
            && !am_uses_dreg(ap2, 0) && !am_uses_dreg(ap2, 1))
            freeop(temp_data());
        ssize = addr_temps(ap1) + addr_temps(ap2);
        if (ssize < 2) {
            ap3 = temp_addr();
            ap4 = ssize == 0 ? temp_addr() : NULL;
            freeop(ap4);
            freeop(ap3);
        }
        ssize = total;

        if (ap2->mode == am_areg || ap2->mode == am_dreg)
            gen_code(op_move, 4, ap2, push);
        else
            gen_code(op_pea, 0, ap2, NULL);

        if (ap1->mode == am_areg || ap1->mode == am_dreg)
            gen_code(op_move, 4, ap1, push);
        else
            gen_code(op_pea, 0, ap1, NULL);

        freeop(ap2);
        freeop(ap1);

        ap3 = temp_data();
        ap4 = temp_addr();
        ap5 = temp_addr();

        gen_code(op_move, 4, pop, ap5);
        gen_code(op_move, 4, pop, ap4);
    }

    ap4->mode = ap5->mode = am_ainc;
    if (ssize < COPY_LOOP_MIN) {
        while (ssize >= 4) {
            gen_code(op_move, 4, ap4, ap5);
            ssize -= 4;
        }
    }
    else {
        /*
         * dbra decrements then branches while the word is not -1, so it
         * copies (count+1) longs.  ssize/4 would write one long past the
         * dest (48-byte Rec_Type became 52) and smash the next malloc.
         */
        gen_code(op_move, 4, make_immed(safe_ldiv((long) ssize, 4) - 1L), ap3);
        begin_label = nextlabel++;
        gen_label(begin_label);
        gen_code(op_move, 4, ap4, ap5);
        gen_code(op_dbra, 0, ap3, make_label(begin_label));
        ssize = (int)safe_lmod((long) ssize, 4L);
    }
    if (ssize >= 2) {
        gen_code(op_move, 2, ap4, ap5);
        ssize -= 2;
    }
    if (ssize >= 1) {
        gen_code(op_move, 1, ap4, ap5);
        ssize -= 1;
    }

    if (inplace) {
        freeop(ap3);
        freeop(ap2);
        freeop(ap1);
    }
    else {
        freeop(ap5);
        freeop(ap4);
        freeop(ap3);
    }

    if (novalue)
        return request_reg(ap1);
    /* ap5 was left just past the copy */
    ap3 = temp_addr();
    gen_code(op_lea, 0, make_indx((int) ap5->preg, (long) -total), ap3);
    return ap3;
}

struct amode   *
gen_assign(node, flags, size)

/*
 * generate code for an assignment node. if the size of the assignment
 * destination is larger than the size passed then everything below this node
 * will be evaluated with the assignment size.
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3, *ap4;
    int             ssize, is_signed, size1, size2;
    int             logic = 2;
    int             want = size;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_assign.\n" );
#endif
        return NULL;
    }

    if (node->v.p[0]->nodetype == en_m_ref) {
        return (gen_massign(node, flags, size));
    }

	ssize = size1 = natural_size( node->v.p[0] );
	size2 = natural_size( node->v.p[1] );
    /*
     * Icon ~0UL is a byte under value-range sizing.  Store at the
     * destination width so ULONG best = ~0UL is move.l #-1, not
     * move.b #0xFF zero-extended to 255.
     */
    if (size1 > size2 && node->v.p[1] != NULL) {
        switch (node->v.p[1]->nodetype) {
        case en_icon:
        case en_compl:
        case en_uminus:
        /*
         * Carrying arithmetic is int arithmetic in C: long r = c * 300
         * (uchar) was mulu'd, then ext.l'd from a word (200 -> -5536);
         * r = s + 30000 was add.w.  Evaluate at the destination width.
         */
        case en_add:
        case en_sub:
        case en_uadd:
        case en_usub:
        case en_mul:
        case en_umul:
        case en_lsh:
            size2 = size1;
            break;
        /*
         * d = u & ~0x40 (long d, unsigned char u) was and.b, then ext.w /
         * ext.l: 0x82 became -126.  Keep the narrow width only when the
         * operands agree on how the result widens.  Likewise c ? a : b,
         * (x, y) and a value assigned on the way.  A quotient of ints
         * is an int: r = (s * 960) / t kept only its low word.
         */
        case en_and:
        case en_or:
        case en_xor:
        case en_cond:
        case en_void:
        case en_assign:
        case en_ainc:
        case en_adec:
        case en_div:
        case en_udiv:
        case en_mod:
        case en_umod:
            logic = logic_sign(node->v.p[1], size2);
            if (logic == 2)
                size2 = size1;
            break;
        default:
            break;
        }
    }

    switch (node->v.p[0]->nodetype) {
    case en_ub_ref:
    case en_uw_ref:
    case en_ul_ref:
        is_signed = 0; 
		break;
    case en_ull_ref:
        is_signed = 0; 
		break;
    case en_b_ref:
    case en_w_ref:
    case en_l_ref:
    case en_ll_ref:
    case en_f_ref:
    case en_tempref:
    case en_d_ref:
		is_signed = 1;
        break;
	default:
#if AC_DEBUG
		fprintf(AC_DIAG_STREAM, "DIAG -- Uncoded LHS\n" );
#endif
		break;
    }
    /*
     * A narrower right side is widened by its own type, not the
     * destination's: the optimizer drops the en_cwl of
     * "unsigned int i = us[k]" (i in a register), leaving a bare
     * en_uw_ref, and the destination's signedness gave ext.l
     * (0xFFFF -> -1; LHA's make_table rejected its own tables).
     */
    switch (node->v.p[1]->nodetype) {
    case en_ub_ref:
    case en_uw_ref:
        is_signed = 0;
        break;
    case en_b_ref:
    case en_w_ref:
        is_signed = 1;
        break;
    case en_tempref:
    case en_cbl:
    case en_cwl:
        is_signed = node->v.p[1]->signedflag != 0;
        break;
    case en_and:
    case en_or:
    case en_xor:
    case en_cond:
    case en_void:
    case en_assign:
    case en_ainc:
    case en_adec:
        if (logic == 0 || logic == 1)
            is_signed = logic;
        break;
    default:
        break;
    }

    if (ssize > size)
        size = ssize;

    if (ssize == 8) {
        struct enode   *lv = node->v.p[0];

        if ((node->v.p[1]->nodetype == en_llmul
             || node->v.p[1]->nodetype == en_ullmul)
            && (lv->nodetype == en_ll_ref || lv->nodetype == en_ull_ref)
            && lv->v.p[0] != NULL && lv->v.p[0]->nodetype == en_autocon) {
            mul64_node = node->v.p[1];
            mul64_dest = make_frame_ref(lv->v.p[0]->v.i);
        }
        ap1 = gen_expr(node->v.p[1], F_ALL | F_FREG | F_IMMED, size);
        mul64_node = NULL;
        mul64_dest = NULL;
        ap2 = gen_expr(node->v.p[0], F_ALL | F_MEM, size);

        /* fd->t[2] = f(): the value goes back to D0:D1, or its index to D0 */
        if (ap1->mode == am_freg || am_uses_dreg(ap1, 0)
            || am_uses_dreg(ap1, 1))
            ll_unindex(ap2);
        validate(ap2);
        validate(ap1);

        ap4 = copy_addr(ap2);
        if (ap1->mode == am_freg) {
            /* D0=high, D1=low (same as soft-float double return) */
            gen_code(op_move, 4, makedreg((enum e_am) 0), ap4);
            ap4 = make_delta(ap4, 4);
            gen_code(op_move, 4, makedreg((enum e_am) 1), ap4);
            freeop(ap2);
        }
        else if (ap1->mode == am_immed && ap1->offset != NULL
                 && ap1->offset->nodetype == en_icon) {
            gen_code(op_move, 4, make_immed(llcon_hi(ap1->offset)), ap4);
            ap4 = make_delta(ap4, 4);
            gen_code(op_move, 4, make_immed(llcon_lo(ap1->offset)), ap4);
            freeop(ap2);
        }
        else {
            ap1 = ll_to_mem(ap1);
            if (!equal_address(ap1, ap4)) {     /* not already there */
                ap3 = copy_addr(ap1);
                gen_code(op_move, 4, ap3, ap4);
                ap3 = make_delta(ap3, 4);
                ap4 = make_delta(ap4, 4);
                gen_code(op_move, 4, ap3, ap4);
            }
            freeop(ap2);
        }
        return ap1;
    }
    else {
        ap2 = gen_expr( node->v.p[1], F_ALL,  size2 );

        if (ap2->mode == am_areg && ssize == 1) 
            make_legal(ap2, F_DREG, 4); /* Don't allow move.b A0,D0 */
        else if (ap2->mode == am_immed && ap2->offset->nodetype != en_icon) 
            make_legal(ap2, F_AREG, 4); /* Don't allow move.l #_label,D0 */

        if (size2 != size1) {
            make_legal( ap2, F_AREG | F_DREG, size2 );
            do_extend( ap2, size2, size1, F_AREG | F_DREG, is_signed );
        }
  
        ap1 = gen_expr( node->v.p[0], F_ALL, size1 );

        validate(ap1);
        validate(ap2);

        if (!node->signedflag && ssize != 4)
            gen_code(op_move, 4, make_immed((long) 0), ap1);

        gen_code(op_move, size1, ap2, ap1);

        freeop(ap1);
        freeop(ap2);

        if (ap2->mode == am_immed && ap2->offset->nodetype == en_icon) {
            if (ap1->mode != am_areg && ap1->mode != am_dreg)   /* x = y = 0 */
                return ap2;
        }

        ap1 = request_reg(ap1);
        /*
         * The value at the width asked for: (*d++ = *s++) != 0 compared
         * as an int stored the byte and then tested the long at (An).
         * A word use of a byte needs it too: (uc = x) == 200 compares as
         * a word and read the byte's slot with move.w (an odd address).
         */
        if (want > ssize && ssize < 4 && !(flags & F_NOVALUE)) {
            make_legal(ap1, F_DREG | F_VOL, ssize);
            extend_inplace(ap1, ssize, want, lhs_signed(node->v.p[0]));
        }
        return ap1;
    }
}

struct amode   *
gen_aincdec(node, flags, size, op)

/*
 * generate an auto increment or decrement node. op should be either op_add
 * (for increment) or op_sub (for decrement).
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2;
    int             siz1, amount;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_aincdec.\n" );
#endif
        return NULL;
    }

    siz1 = natural_size(node->v.p[0]);

    amount = node->v.p[1]->v.i;

    if (is_ll_expr(node->v.p[0])) {
        /* long long x++ / x--: old value to a fresh slot, then add */
        struct amode   *res, *h1, *l1;

        ap1 = gen_expr(node->v.p[0], F_MEM, 8);
        ap1 = ll_to_mem(ap1);
        ll_unindex(ap1);        /* hist[i]++: ll_binop takes D0/D1 */
        validate(ap1);
        h1 = copy_addr(ap1);
        l1 = make_delta(copy_addr(ap1), 4);
        res = NULL;
        if (!(flags & F_NOVALUE)) {
            res = ll_newslot();
            gen_code(op_move, 4, h1, copy_addr(res));
            gen_code(op_move, 4, l1, make_delta(copy_addr(res), 4));
        }
        ll_binop(op, h1, l1, h1, l1, make_immed(0L),
                 make_immed((long) amount));
        freeop(ap1);
        return res == NULL ? NULL : ll_result(res, flags);
    }

    if (flags & F_NOVALUE) {/* dont need result */
        ap1 = gen_expr(node->v.p[0], F_ALL, siz1);
        gen_code(op, siz1, make_immed( amount ), ap1 );
        freeop(ap1);
        return NULL;
    }
    if ((flags & F_DREG) || siz1 < 4)
        ap2 = temp_data();      /* narrow values extend in a D-reg */
    else
        ap2 = temp_addr();

    ap1 = gen_expr(node->v.p[0], F_ALL, siz1);
    validate(ap1);
    gen_code(op_move, siz1, ap1, ap2);
    gen_code(op, siz1, make_immed(amount), ap1 );
    freeop(ap1);
    /*
     * Extend the old value (ap2), not the variable: buf[pos++] with an
     * unsigned short pos indexed with whatever was in ap2's high word.
     */
    if (size > siz1 && siz1 < 4)
        extend_inplace(ap2, siz1, size, lhs_signed(node->v.p[0]));
    make_legal(ap2, flags, size);
    return ap2;
}

int
getsize(node)

/*
 * return the (hopefully) base type size of a node.
 */
    struct enode   *node;
{
    int             siz0, siz1;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_assign && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_m_ref)
        return 4;               /* the value of a struct copy: its address */
    switch (node->nodetype) {
    case en_icon:
        if (node->size == 8)
            return 8;
        return 4;
    case en_d_ref:
    case en_cld:
    case en_cfd:
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:
    case en_fnegd:
    case en_faincd:
    case en_fadecd:
    case en_ll_ref:
    case en_ull_ref:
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
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
        return 8;
    case en_fcall:
        return (node->size) < stdint.size ? stdint.size : (node->size);
    case en_labcon:
    case en_nacon:
    case en_autocon:
    case en_l_ref:
    case en_ul_ref:
    case en_tempref:
    case en_cbl:
    case en_cwl:
    case en_clf:
    case en_cfl:
    case en_cdl:
    case en_cdf:
    case en_llcl:
    case en_llcul:
    case en_f_ref:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:
    case en_fnegs:
    case en_faincs:
    case en_fadecs:
        return 4;
    case en_b_ref:
    case en_ub_ref:
        return 2;
    case en_cbw:
    case en_w_ref:
    case en_uw_ref:
        return 2;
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
    case en_land:
    case en_lor:
    case en_not:
        return 4;
    case en_compl:
        return is_ll_expr(node) ? 8 : 4;
    case en_uminus:
    case en_assign:
    case en_ainc:
    case en_adec:
        return getsize(node->v.p[0]);
    case en_add:
    case en_sub:
    case en_uadd:
    case en_usub:
    case en_mul:
    case en_umul:
    case en_div:
    case en_udiv:
    case en_mod:
    case en_umod:
    case en_and:
    case en_or:
    case en_xor:
    case en_lsh:
    case en_rsh:

    case en_asadd:
    case en_assub:
    case en_asuadd:
    case en_asusub:
    case en_asmul:
    case en_asdiv:
    case en_asmod:
    case en_asumul:
    case en_asudiv:
    case en_asumod:
    case en_asand:
    case en_asor:
    case en_aseor:
    case en_aslsh:
    case en_asrsh:
        siz0 = getsize(node->v.p[0]);
        siz1 = getsize(node->v.p[1]);
        if (siz1 > siz0)
            return siz1;
        else
            return siz0;
    case en_cond:
        if (node->v.p[1] != NULL && node->v.p[1]->nodetype == en_void) {
            siz0 = getsize(node->v.p[1]->v.p[0]);
            siz1 = getsize(node->v.p[1]->v.p[1]);
            return siz1 > siz0 ? siz1 : siz0;
        }
        /* fall through */
    case en_void:
        return getsize(node->v.p[1]);
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- getsize error.\n" );
#endif
        break;
    }
    return 0;
}

/*
 * Copy SSIZE bytes from (SRC)+ to (DST)+; CNT is a data temporary for
 * the dbra count.  Shared by struct assignment and struct arguments.
 */
static void
copy_ainc(src, dst, cnt, ssize)
    struct amode   *src, *dst, *cnt;
    int             ssize;
{
    int             begin_label;

    src->mode = dst->mode = am_ainc;
    if (ssize < COPY_LOOP_MIN) {
        while (ssize >= 4) {
            gen_code(op_move, 4, src, dst);
            ssize -= 4;
        }
    }
    else {
        /* dbra copies count+1 longs */
        gen_code(op_move, 4, make_immed(safe_ldiv((long) ssize, 4) - 1L), cnt);
        begin_label = nextlabel++;
        gen_label(begin_label);
        gen_code(op_move, 4, src, dst);
        gen_code(op_dbra, 0, cnt, make_label(begin_label));
        ssize = (int) safe_lmod((long) ssize, 4L);
    }
    if (ssize >= 2) {
        gen_code(op_move, 2, src, dst);
        ssize -= 2;
    }
    if (ssize >= 1)
        gen_code(op_move, 1, src, dst);
}

/*
 * Push a struct argument by value (EP is en_m_ref: address, size).  It
 * takes whole longs: 1- and 2-byte structs sit in the low bytes of a
 * long like char/short arguments, others start the slot (Func.c
 * param_set_offset).
 */
static int
push_struct(ep)
    struct enode   *ep;
{
    struct amode   *ap1, *cnt, *src, *dst;
    int             n, slot;

    n = (int) ep->v.p[1]->v.i;
    slot = (n <= 2) ? 4 : ((n + 3) & ~3);

    /*
     * The expression's value is the source address.  One instruction
     * moves it into SRC, so SRC may reuse a register ap1 reads.
     */
    ap1 = gen_expr(ep->v.p[0], F_ALL, 4);
    validate(ap1);
    freeop(ap1);
    cnt = temp_data();
    src = temp_addr();
    dst = temp_addr();
    if (!(ap1->mode == am_areg && ap1->preg == src->preg))
        gen_code(op_move, 4, ap1, src);
    gen_code(op_lea, 0, make_indx(7, (long) -slot), makeareg(am_xpc));
    if (n <= 2)
        gen_code(op_lea, 0, make_indx(7, (long) (4 - n)), dst);
    else
        gen_code(op_move, 4, makeareg(am_xpc), dst);
    copy_ainc(src, dst, cnt, n);
    freeop(dst);
    freeop(src);
    freeop(cnt);
    return slot;
}

int
push_param(ep, size)

/*
 * push the operand expression onto the stack. Return size pushed
 */
    struct enode   *ep;
    int             size;
{
    struct amode   *ap1, *ap2;

    if (ep == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL pointer in push_param\n" );
#endif
        return (0);
    }

    if (ep->nodetype == en_m_ref)
        return push_struct(ep);

    /*
     * Every argument takes at least an int slot (default promotions;
     * parmlist counts 4).  getsize() of short arithmetic such as
     * lib_NegSize + lib_PosSize is 2, which pushed a word while the
     * callee (or a libcall stub's move.l n(A7),D0) read a longword:
     * FreeMem got size<<16 | junk and corrupted the free list.
     * gen_expr at size 4 widens the operands before the operation.
     */
    if (size > 0 && size < 4)
        size = 4;

    /*
     * &p->field with p in an address register: pea d(An), not
     * move.l An,D0 / addq.l #d,D0 / move.l D0,-(A7).
     */
    if (size == 4 && ep->nodetype == en_add
        && ep->v.p[0]->nodetype == en_tempref && ep->v.p[0]->v.i >= 8
        && ep->v.p[1]->nodetype == en_icon
        && ep->v.p[1]->v.i >= -32768L && ep->v.p[1]->v.i <= 32767L
        && ICON16L(ep->v.p[1]->v.i) == ep->v.p[1]->v.i) {
        ap1 = gen_expr(ep->v.p[0], F_AREG, 4);
        ap2 = (struct amode *) xalloc(sizeof(struct amode));
        ap2->mode = am_indx;
        ap2->preg = ap1->preg;
        ap2->offset = makenode(en_icon, ep->v.p[1]->v.i, NULL);
        gen_code(op_pea, 0, ap2, NULL);
        freeop(ap1);
        return 4;
    }

    if (size == 8)
        ap1 = gen_expr(ep, F_ALL | F_FREG, size);
    else
        ap1 = gen_expr(ep, F_ALL, size);

    if (ap1->mode == am_freg) {
        gen_code(op_move, 4, makedreg((enum e_am) 1), push);
        gen_code(op_move, 4, makedreg((enum e_am) 0), push);
        size = 8;
    }
    else {
        if (size <= 4)
            gen_code(op_move, size, ap1, push);
        else {
            ap2 = copy_addr(ap1);
            ap2 = make_delta(ap2, 4);
            gen_code(op_move, 4, ap2, push);
            ap2 = copy_addr(ap1);
            gen_code(op_move, 4, ap2, push);
            size = 8;
        }
    }
    freeop(ap1);

    return size;
}

int
gen_parms(plist)

/*
 * push a list of parameters onto the stack and return the number of
 * parameters pushed.
 */
    struct enode   *plist;
{
    int             i, size;

    i = 0;
    if (plist != NULL)
        plist = plist->v.p[0];
    while (plist != NULL) {
        size = getsize(plist->v.p[0]);
        i += push_param(plist->v.p[0], size);
        plist = plist->v.p[1];
    }
    return i;
}

/*
 * SAS/C __regargs call arguments: the first two integral parameters in
 * D0/D1, the first two pointers in A0/A1, everything else pushed right
 * to left as usual.  Registers are loaded directly, not pushed and
 * popped:
 *   1. stack arguments, right to left
 *   2. (call through a pointer) the target address, pushed unless
 *      it is simple (then step 7 loads it directly)
 *   3. complex register arguments but the last: evaluated and pushed
 *   4. the last complex one: evaluated straight into its register
 *   5. the pushed ones popped into theirs
 *   6. simple ones (constants, addresses, 32-bit variables, register
 *      variables) loaded directly - no temporaries, so nothing loaded
 *      earlier is disturbed
 *   7. (pointer call) the target popped into A2
 * Returns the bytes of stack arguments, or -1 if there are too many
 * arguments to sort (the caller then pushes and pops as before).
 */
#define RA_MAXARGS 32

static int
ra_simple_arg(ep)
    struct enode   *ep;
{
    struct enode   *c;

    if (ep == NULL || getsize(ep) != 4)
        return 0;
    switch (ep->nodetype) {
    case en_icon:
    case en_labcon:
    case en_nacon:
    case en_tempref:
        return 1;
    case en_l_ref:
    case en_ul_ref:
        c = ep->v.p[0];
        return c != NULL && (c->nodetype == en_autocon
                             || c->nodetype == en_labcon
                             || c->nodetype == en_nacon);
    default:
        break;
    }
    return 0;
}

static struct amode *
ra_reg(place)
    int             place;
{
    if (place == RA_D0)
        return makedreg((enum e_am) 0);
    if (place == RA_D1)
        return makedreg((enum e_am) 1);
    if (place == RA_A0)
        return makeareg((enum e_am) 0);
    return makeareg((enum e_am) 1);
}

static void
ra_load(ap, place)
    struct amode   *ap;
    int             place;
{
    struct amode   *r;

    r = ra_reg(place);
    if (ap->mode == r->mode && ap->preg == r->preg)
        return;
    gen_code(op_move, 4, ap, r);
}

/*
 * &p->field with p a register variable, for an A0/A1 argument: lea
 * d(Ap),Ar (p in D2-D7: move.l Dp,Ar first), needing no temporary.
 */
static int
ra_addr_arg(ep, place)
    struct enode   *ep;
    int             place;
{
    return (place == RA_A0 || place == RA_A1) && ep != NULL
        && ep->nodetype == en_add && ep->v.p[0] != NULL
        && ep->v.p[0]->nodetype == en_tempref
        && ((ep->v.p[0]->v.i >= 2 && ep->v.p[0]->v.i <= 7)
            || (ep->v.p[0]->v.i >= 10 && ep->v.p[0]->v.i <= 14))
        && ep->v.p[1] != NULL
        && ep->v.p[1]->nodetype == en_icon
        && ep->v.p[1]->v.i >= -32768L && ep->v.p[1]->v.i <= 32767L
        && ICON16L(ep->v.p[1]->v.i) == ep->v.p[1]->v.i;
}

static struct amode *
ra_addr_mode(ep, rp)
    struct enode   *ep;
    struct amode   *rp;
{
    struct amode   *ap;
    int             b;

    b = (int) ep->v.p[0]->v.i;
    if (b < 8) {
        gen_code(op_move, 4, makedreg((enum e_am) b), rp);
        b = 8 + (int) rp->preg;
    }
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_indx;
    ap->preg = (enum e_am) (b - 8);
    ap->offset = makenode(en_icon, ep->v.p[1]->v.i, NULL);
    return ap;
}

static int
ra_simple_at(ep, place)
    struct enode   *ep;
    int             place;
{
    return ra_simple_arg(ep) || ra_addr_arg(ep, place);
}

static int
gen_ra_parms(plist, fn_tp, target)
    struct enode   *plist;
    TYP            *fn_tp;
    struct enode   *target;
{
    struct enode   *args[RA_MAXARGS];
    struct enode   *chain;
    int             place[RA_MAXARGS];
    int             pushed[RA_MAXARGS];
    int             n, k, nd, na, bytes, last, npushed;
    SYM            *sp;
    struct amode   *ap;

    n = 0;
    chain = (plist != NULL) ? plist->v.p[0] : NULL;     /* last arg first */
    while (chain != NULL) {
        if (n == RA_MAXARGS)
            return -1;
        args[n++] = chain->v.p[0];
        chain = chain->v.p[1];
    }
    fn_tp = fn_type_peel(fn_tp);
    nd = 0;
    na = 0;
    sp = (fn_tp != NULL) ? fn_tp->lst.head : NULL;
    for (k = n - 1; k >= 0; --k) {      /* parameters in source order */
        if (sp != NULL) {
            place[k] = ra_assign(sp->tp, &nd, &na);
            sp = sp->next;
        }
        else
            place[k] = RA_STACK;
    }

    bytes = 0;
    for (k = 0; k < n; ++k)
        if (place[k] == RA_STACK)
            bytes += push_param(args[k], getsize(args[k]));
    if (target != NULL && !ra_simple_arg(target)) {
        ap = gen_expr(target, F_ALL | F_IMMED, 4);
        gen_code(op_move, 4, ap, push);
        freeop(ap);
    }

    last = -1;
    for (k = 0; k < n; ++k)
        if (place[k] != RA_STACK && !ra_simple_at(args[k], place[k]))
            last = k;
    npushed = 0;
    for (k = 0; k < n; ++k) {
        if (place[k] == RA_STACK || k == last
            || ra_simple_at(args[k], place[k]))
            continue;
        push_param(args[k], getsize(args[k]));
        pushed[npushed++] = k;
    }
    if (last >= 0) {
        if (place[last] == RA_D0 || place[last] == RA_D1) {
            ap = gen_expr(args[last], F_DREG | F_IMMED, 4);
            make_legal(ap, F_DREG | F_IMMED, 4);
        }
        else {
            ap = gen_expr(args[last], F_AREG | F_DREG | F_IMMED, 4);
            make_legal(ap, F_AREG | F_DREG | F_IMMED, 4);
        }
        ra_load(ap, place[last]);
        freeop(ap);
    }
    while (npushed > 0) {
        k = pushed[--npushed];
        gen_code(op_move, 4, pop, ra_reg(place[k]));
    }
    for (k = 0; k < n; ++k)
        if (place[k] != RA_STACK && ra_addr_arg(args[k], place[k]))
            gen_code(op_lea, 0, ra_addr_mode(args[k], ra_reg(place[k])),
                     ra_reg(place[k]));
        else if (place[k] != RA_STACK && ra_simple_arg(args[k])) {
            ap = gen_expr(args[k], F_ALL | F_IMMED, 4);
            ra_load(ap, place[k]);
            freeop(ap);
        }
    if (target != NULL) {
        if (ra_simple_arg(target)) {
            ap = gen_expr(target, F_ALL | F_IMMED, 4);
            gen_code(op_move, 4, ap, makeareg((enum e_am) 2));
            freeop(ap);
        }
        else
            gen_code(op_move, 4, pop, makeareg((enum e_am) 2));
    }
    return bytes;
}

/*
 * A #pragma libcall call with its arguments evaluated straight into the
 * LVO's registers, the gen_ra_parms way: complex arguments but the last
 * pushed and popped into theirs, the last evaluated into its register,
 * simple ones (no temporaries) loaded last.  The old path pushed every
 * argument, saved A2-A6, reloaded each register from the stack and
 * popped: 20-25 bytes more per call.  Only D2-D7/A2/A3 targets (callee
 * saved) and A6 (when the prologue does not already save it) are kept
 * round the call.  Falls back (0) for doubles, tagcalls, local bases,
 * and targets that are register variables of this function.
 */
extern int      lvo_lookup();
extern struct amode *make_mask();
extern int      lvo_a6_saved;
extern struct amode *base_cell();

static int
gen_lvo_direct(node)
    struct enode   *node;
{
    struct enode   *args[8], *chain, *src[8];
    int             regs[8], pushed[8];
    int             num, ret, n, k, r, last, npushed, mask;
    long            liboffset;
    char           *base;
    struct amode   *ap, *rp;

    if (Options.Frame == 6 || node->size > 4
        || !lvo_lookup(node, regs, &num, &ret, &liboffset, &base))
        return 0;
    n = 0;
    chain = (node->v.p[1] != NULL) ? node->v.p[1]->v.p[0] : NULL;
    while (chain != NULL) {         /* last argument first */
        if (n == 8)
            return 0;
        args[n++] = chain->v.p[0];
        chain = chain->v.p[1];
    }
    if (n != num)
        return 0;
    mask = 0;
    for (k = 0; k < n; ++k) {
        src[k] = args[n - 1 - k];
        r = regs[k];
        if (getsize(src[k]) != 4 || r >= 12 || (mask & (1 << r)))
            return 0;               /* A4-A7, a double, a repeat */
        if ((r >= 2 && r <= 7) || r >= 10) {
            if (save_mask & (1 << r))
                return 0;           /* a register variable here */
        }
        mask |= 1 << r;
    }
    mask &= ~((1 << 0) | (1 << 1) | (1 << 8) | (1 << 9));
    if (!lvo_a6_saved)
        mask |= 1 << 14;
    /* cclib.library printf/memcpy smash A2 and A5 (lvo_emit) */
    if (strcmp(base, "CCLibBase") == 0)
        mask |= (1 << 10) | (1 << 11) | (1 << 12) | (1 << 13) | (1 << 14);
    if (mask != 0)
        gen_code(op_movem, 4, make_mask(mask), push);

    last = -1;
    for (k = 0; k < n; ++k)
        if (!ra_simple_arg(src[k]))
            last = k;
    npushed = 0;
    for (k = 0; k < n; ++k) {
        if (k == last || ra_simple_arg(src[k]))
            continue;
        push_param(src[k], 4);
        pushed[npushed++] = k;
    }
    if (last >= 0) {
        rp = regs[last] < 8 ? makedreg((enum e_am) regs[last])
            : makeareg((enum e_am) (regs[last] - 8));
        if (regs[last] < 8) {
            ap = gen_expr(src[last], F_DREG | F_IMMED, 4);
            make_legal(ap, F_DREG | F_IMMED, 4);
        }
        else {
            ap = gen_expr(src[last], F_AREG | F_DREG | F_IMMED, 4);
            make_legal(ap, F_AREG | F_DREG | F_IMMED, 4);
        }
        if (ap->mode != rp->mode || ap->preg != rp->preg)
            gen_code(op_move, 4, ap, rp);
        freeop(ap);
    }
    while (npushed > 0) {
        k = pushed[--npushed];
        rp = regs[k] < 8 ? makedreg((enum e_am) regs[k])
            : makeareg((enum e_am) (regs[k] - 8));
        gen_code(op_move, 4, pop, rp);
    }
    for (k = 0; k < n; ++k)
        if (ra_simple_arg(src[k])) {
            rp = regs[k] < 8 ? makedreg((enum e_am) regs[k])
                : makeareg((enum e_am) (regs[k] - 8));
            ap = gen_expr(src[k], F_ALL | F_IMMED, 4);
            if (ap->mode != rp->mode || ap->preg != rp->preg)
                gen_code(op_move, 4, ap, rp);
            freeop(ap);
        }
    gen_code(op_move, 4, base_cell(base), makeareg(6));
    gen_code(op_jsr, 0, make_indx(6, -liboffset), NULL);
    if (ret != 0)
        gen_code(op_move, 4, ret < 8 ? makedreg((enum e_am) ret)
                 : makeareg((enum e_am) (ret - 8)), makedreg((enum e_am) 0));
    if (mask != 0)
        gen_code(op_movem, 4, pop, make_mask(mask));
    return 1;
}

static int
call_arg_list(plist, args, maxn)
    struct enode   *plist;
    struct enode  **args;
    int             maxn;
{
    struct enode   *chain;
    struct enode   *tmp[16];
    int             n;
    int             i;

    n = 0;
    if (plist == NULL)
        return 0;
    if (plist->nodetype == en_info)
        chain = plist->v.p[0];
    else
        chain = plist;
    while (chain != NULL && n < 16) {
        tmp[n] = chain->v.p[0];
        n++;
        chain = chain->v.p[1];
    }
    if (n > maxn)
        return -1;
    for (i = 0; i < n; i++)
        args[i] = tmp[n - 1 - i];
    return n;
}

static void
inline_remap_expr(node, rec, new_parm, loc_base)
    struct enode   *node;
    struct ac_inline *rec;
    long           *new_parm;
    long            loc_base;
{
    int             i;

    if (node == NULL)
        return;
    if (node->nodetype == en_autocon) {
        for (i = 0; i < rec->nparms; i++) {
            if (node->v.i == rec->parm_off[i]) {
                node->v.i = new_parm[i];
                return;
            }
        }
        if (node->v.i < 0 && rec->locbytes > 0)
            node->v.i = loc_base + rec->locbytes + node->v.i;
        return;
    }
    switch (node->nodetype) {
    case en_icon:
    case en_labcon:
    case en_nacon:
    case en_fcon:
    case en_tempref:
        break;
    default:
        inline_remap_expr(node->v.p[0], rec, new_parm, loc_base);
        inline_remap_expr(node->v.p[1], rec, new_parm, loc_base);
        break;
    }
}

static void
inline_remap_stmt(stmt, rec, new_parm, loc_base)
    struct snode   *stmt;
    struct ac_inline *rec;
    long           *new_parm;
    long            loc_base;
{
    while (stmt != NULL) {
        inline_remap_expr(stmt->exp, rec, new_parm, loc_base);
        if (stmt->stype == st_for) {
            inline_remap_expr((struct enode *) stmt->label, rec,
                              new_parm, loc_base);
            inline_remap_expr((struct enode *) stmt->s2, rec,
                              new_parm, loc_base);
            inline_remap_stmt(stmt->s1, rec, new_parm, loc_base);
        }
        else if (stmt->stype == st_case) {
            if (stmt->s1 != NULL)
                inline_remap_stmt(stmt->s1, rec, new_parm, loc_base);
        }
        else {
            if (stmt->s1 != NULL)
                inline_remap_stmt(stmt->s1, rec, new_parm, loc_base);
            if (stmt->s2 != NULL)
                inline_remap_stmt(stmt->s2, rec, new_parm, loc_base);
        }
        stmt = stmt->next;
    }
}

struct amode   *
try_inline_call(node, flags)
    struct enode   *node;
    int             flags;
{
    (void) node;
    (void) flags;
    return NULL;
}

struct amode   *
gen_fcall(node, flags)

/*
 * generate a function call node and return the address mode of the result.
 */
    struct enode   *node;
    int             flags;
{
    struct amode   *ap, *result;
    int             i;
    int             ra_done;
    int             lvo_done;
    TYP            *ind_tp;
    struct amode   *sret;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_fcall.\n" );
#endif
        return NULL;
    }

    result = try_inline_call(node, flags);
    if (result != NULL)
        return result;
    result = try_expand_memop(node, flags);
    if (result != NULL)
        return result;

    /*
     * __regargs call through a function pointer.  The register arguments
     * fill D0/D1/A0/A1, and the only temporaries are A0/A1, so the target
     * waits in A2 (saved before the arguments are pushed, restored after).
     */
    ind_tp = NULL;
    if (node->v.p[0] != NULL && node->v.p[0]->nodetype != en_nacon) {
        ind_tp = call_noted_type(node->v.p[1]);
        if (ind_tp != NULL
            && (!fn_type_regargs(ind_tp) || ra_count_from_type(ind_tp) == 0))
            ind_tp = NULL;
    }

    flush_regs();       /* Push the used registers on the stack */

    /* struct/union result: space in this frame, its address pushed last */
    sret = NULL;
    if (node->signedflag == FC_SRET) {
        lc_auto += (node->size + 3) & ~3;
        sret = make_autocon(-lc_auto);
    }

    if (ind_tp != NULL) {
        struct amode   *a2;

        gen_code(op_move, 4, makeareg((enum e_am) 2), push);
        i = gen_ra_parms(node->v.p[1], ind_tp, node->v.p[0]);
        if (i < 0) {
            i = gen_parms(node->v.p[1]);
            ap = gen_expr(node->v.p[0], F_AREG, 4);
            make_legal(ap, F_AREG, 4);
            gen_code(op_move, 4, ap, makeareg((enum e_am) 2));
            freeop(ap);
            i -= ra_pop_from_type(ind_tp);
        }
        if (sret != NULL) {
            gen_code(op_pea, 0, copy_addr(sret), NULL);
            i += 4;
        }
        a2 = makeareg((enum e_am) 2);
        a2->mode = am_ind;
        gen_code(op_jsr, 0, a2, NULL);
        if (i > 0)
            gen_code(op_add, 4, make_immed((long) i), makeareg(am_xpc));
        gen_code(op_move, 4, pop, makeareg((enum e_am) 2));
    }
    else {
    /* Named __regargs callee: load its registers directly. */
    ra_done = 0;
    if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_nacon
        && node->v.p[0]->v.sp != NULL
        && !fn_is_main_name(node->v.p[0]->v.sp)) {
        SYM            *rsp;

        rsp = gsearch(node->v.p[0]->v.sp);
        if (rsp != NULL && rsp->tp != NULL
            && (fn_type_regargs(rsp->tp) || fn_auto_ra(rsp))
            && ra_count_from_type(rsp->tp) > 0) {
            i = gen_ra_parms(node->v.p[1], rsp->tp, (struct enode *) NULL);
            ra_done = (i >= 0);
        }
    }
    lvo_done = (!ra_done && gen_lvo_direct(node));
    if (!ra_done && !lvo_done)
        i = gen_parms(node->v.p[1]);    /* generate parameters */
    if (sret != NULL && !lvo_done) {
        gen_code(op_pea, 0, copy_addr(sret), NULL);
        i += 4;
    }

    if (!lvo_done && !gen_builtins(node, i) && !gen_asmcall(node, i)) {
        if (!gen_libcall(node, i)) {
            if (!gen_flibcall(node, i)) {
                if (!gen_syscall(node, i)) {
                    if (!gen_tagcall(node, i)) {
                        {
                            SYM            *csp;
                            TYP            *ftp;
                            int             leftover;
                            int             popped;

                            leftover = i;
                            ftp = NULL;
                            if (node->v.p[0] != NULL
                                && node->v.p[0]->nodetype == en_nacon) {
                                csp = gsearch(node->v.p[0]->v.sp);
                                if (csp != NULL)
                                    ftp = csp->tp;
                            }
                            if (!ra_done && ftp != NULL
                                && (fn_type_regargs(ftp) || fn_auto_ra(csp))
                                && (node->v.p[0]->v.sp == NULL
                                    || !fn_is_main_name(node->v.p[0]->v.sp))) {
                                popped = ra_pop_from_type(ftp);
                                leftover = i - popped;
                                if (leftover < 0)
                                    leftover = 0;
                            }
                            i = leftover;
                        }
                        if (node->v.p[0]->nodetype == en_nacon) {
                            /*
                             * bsr.w (4 bytes) for functions, here or external
                             * (A68k 4.x takes "bsr _f" before "XREF _f";
                             * the linker adds ALVs).  jsr.abs (6 bytes)
                             * under -code=far and for __far functions.
                             */
                            SYM            *csp;
                            int             use_bsr;

                            use_bsr = 0;
                            csp = gsearch(node->v.p[0]->v.sp);
                            if (csp != NULL) {
                                if (csp->storage_class == sc_static)
                                    use_bsr = 1;
                                else if (csp->storage_class != sc_library
                                         && csp->tp != NULL
                                         && (csp->tp->type == bt_ifunc
                                             || csp->tp->type == bt_func))
                                    /*
                                     * External functions too (SAS/C
                                     * CODE=NEAR): bsr is an ext_ref16 that
                                     * the linker sends through a JMP.L
                                     * stub (ALV) when out of reach - 2
                                     * bytes and a RELOC32 entry less per
                                     * call than jsr abs.l.
                                     */
                                    use_bsr = 1;
                            }
                            /*
                             * SAS/C code=far (or a __far function): 32-bit
                             * jsr, for modules whose code passes 32K.  A
                             * __near function is always called with bsr.
                             */
                            if (use_bsr && csp->tp != NULL) {
                                int             sec;

                                sec = csp->tp->mem_section;
                                if (sec == 0 && csp->tp->btp != NULL)
                                    sec = csp->tp->btp->mem_section;
                                if (sec == MEM_FAR
                                    || (OPT_REF(OPT_OFF_CodeFar)
                                        && sec != MEM_NEAR))
                                    use_bsr = 0;
                            }
                            if (csp != NULL
                                && csp->storage_class == sc_external)
                                csp->value.i = 1;   /* XREF it */
                            if (use_bsr)
                                gen_code(op_bsr, 0,
                                         make_offset(node->v.p[0]), NULL);
                            else
                                gen_code(op_jsr, 0,
                                         make_offset(node->v.p[0]), NULL);
                        }
                        else {
                            ap = gen_expr(node->v.p[0], F_AREG, 4);
                            make_legal(ap, F_AREG, 4);
                            ap->mode = am_ind;
                            gen_code(op_jsr, 0, ap, NULL);
                            freeop(ap);
                        }
                        if (i != 0)
                            gen_code(op_add, 4, make_immed((long) i), makeareg(am_xpc));
                    }
                }
            }
        }
    }
    }   /* ind_tp == NULL */

    if (sret != NULL) {
        result = temp_addr();
        gen_code(op_lea, 0, sret, result);
        return result;
    }

    if (node->signedflag == FC_CPLX) {
        /*
         * C99 complex result in registers (float: D0 re, D1 im; double:
         * D0:D1 re, A0:A1 im): park it in a frame temporary, whose
         * address is the value of a struct-typed call.
         */
        struct amode   *t;

        lc_auto += node->size;
        t = make_autocon(-lc_auto);
        gen_code(op_move, 4, makedreg((enum e_am) 0), copy_addr(t));
        gen_code(op_move, 4, makedreg((enum e_am) 1),
                 make_delta(copy_addr(t), 4));
        if (node->size > 8) {
            gen_code(op_move, 4, makeareg((enum e_am) 0),
                     make_delta(copy_addr(t), 8));
            gen_code(op_move, 4, makeareg((enum e_am) 1),
                     make_delta(copy_addr(t), 12));
        }
        result = temp_addr();
        gen_code(op_lea, 0, t, result);
        return result;
    }

    if (flags & F_FREG) {
        result = temp_float();
    }
    else if (node->size >= 8) {
        /*
         * long long / double-sized return: callee leaves hi in D0, lo in D1.
         * Spill to a stack slot so callers see a normal two-word memory value.
         */
        lc_auto += 8;
        result = make_autocon(-lc_auto);
        gen_code(op_move, 4, makedreg((enum e_am) 0), copy_addr(result));
        gen_code(op_move, 4, makedreg((enum e_am) 1),
                 make_delta(copy_addr(result), 4));
    }
    else {
        if (flags & F_DREG)
            result = temp_data();
        else
            result = temp_addr();
        if (result->preg != am_dreg || (flags & F_DREG) == 0)
            gen_code(op_move, 4, makedreg(am_dreg), result);
    }
    return result;
}

struct amode   *
gen_expr(node, flags, size)

/*
 * general expression evaluation. returns the addressing mode of the result.
 */
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;
    struct enode   *ep;
    int             lab0, lab1;
    int             natsize;
    enum e_op       op;

    if (node == NULL)
        return NULL;

    if (is_ll_asop(node))
        return gen_llasop(node, flags);

    switch (node->nodetype) {
    case en_stabn:
        return gen_stabn(node, flags, size);
        break;
    case en_stabs:
        return gen_stabs(node, flags, size);
        break;
    case en_fcon:
        ep = makenode(en_labcon, floatlit(node->v.f), NULL );
        ep = makenode(en_d_ref, ep, NULL );
        return(gen_expr(ep, flags, size));
    case en_labcon:
    case en_nacon:
    case en_icon:
        ap1 = (struct amode *) xalloc(sizeof(struct amode));
        ap1->signedflag = node->signedflag;
        ap1->mode = am_immed;
        ap1->offset = node;
        /*
         * Only true long-long constants (node->size == 8).  The size
         * argument is the caller's preferred width - double contexts
         * pass 8 for F_FREG, which must NOT treat an int icon as a
         * 64-bit bit-pattern (that skipped .Fl2d and broke soft-float).
         */
        if (node->nodetype == en_icon && node->size == 8) {
            /* Materialize 64-bit constant as hi/lo memory words. */
            ap1 = ll_to_mem(ap1);
            make_legal(ap1, flags, 8);
            return ap1;
        }
        if (!(flags & F_IMMED))
            make_legal(ap1, flags, size);
        return (ap1);
    case en_autocon:
        ap2 = (struct amode *) xalloc(sizeof(struct amode));
        ap2->signedflag = node->signedflag;
        ap2->mode = am_immed;
        ap2->preg = (enum e_am) frame_areg();
        ap2->offset = node; /* use as constant node; putconst adjusts */
        if (!(flags & F_IMMED)) {
            natsize = natural_size(node);
            if (natsize > size)
                size = natsize;
            make_legal(ap2, flags, size);
        }
        return (ap2);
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
        return gen_deref(node, flags, size);
    case en_clf:
    case en_cld:
    case en_cfl:
    case en_cfd:
        return gen_fsconvert(node, flags, size);
    case en_cdf:
    case en_cdl:
        return gen_fconvert(node, flags, size);
    case en_cbl:
    case en_cwl:
        return gen_extend(node, flags, size);
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
        return gen_llwiden(node, flags);
    case en_llcl:
    case en_llcul:
        return gen_ll_to_l(node, flags, size);
    case en_tempref:
        ap1 = (struct amode *) xalloc(sizeof(struct amode));
        ap1->signedflag = node->signedflag;
        if (node->v.i < 8) {
            ap1->mode = am_dreg;
            ap1->preg = (enum e_am) (node->v.i);
            ap1->deep = 0;
        }
        else {
            ap1->mode = am_areg;
            ap1->preg = (enum e_am) (node->v.i - 8);
            ap1->deep = 0;
        }
        ap1->tempflag = 0;  /* not a temporary */
        /*
         * A char/short variable in a register (repexpr keeps its width
         * in node->size): only the low bytes hold the value, as stores
         * are move.b/move.w.  A wider read extends the register in
         * place, which keeps the value, so writes still reach it.
         */
        if ((node->size == 1 || node->size == 2) && size > node->size
            && size <= 4 && ap1->mode == am_dreg) {
            if (node->signedflag) {
                if (node->size == 1)
                    gen_code(op_ext, 2, ap1, NULL);
                if (size == 4)
                    gen_code(op_ext, 4, ap1, NULL);
            }
            else
                gen_code(op_and, size,
                         make_immed(node->size == 1 ? 0xffL : 0xffffL), ap1);
        }
        make_legal(ap1, flags, size);
        return ap1;
    case en_fnegd:
        return gen_funary(node, flags, size, op_fneg);
    case en_fnegs:
        return gen_fsunary(node, flags, size, op_fneg);
    case en_uminus:
        if (is_ll_expr(node))
            return gen_llunary(node, flags, op_neg);
        return gen_unary(node, flags, size, op_neg);
    case en_compl:
        if (is_ll_expr(node))
            return gen_llunary(node, flags, op_not);
        return gen_unary(node, flags, size, op_not);
    case en_faddd:
        return gen_fbinary(node, flags, size, op_fadd);
    case en_fadds:
        return gen_fsbinary(node, flags, size, op_fadd);
    case en_add:
        return gen_binary(node, flags, size, op_add);
    case en_lladd:
    case en_ulladd:
        return gen_llbinary(node, flags, size, op_add);
    case en_fsubd:
        return gen_fbinary(node, flags, size, op_fsub);
    case en_fsubs:
        return gen_fsbinary(node, flags, size, op_fsub);
    case en_sub:
        return gen_binary(node, flags, size, op_sub);
    case en_llsub:
    case en_ullsub:
        return gen_llbinary(node, flags, size, op_sub);
    case en_and:
        if (is_ll_expr(node))
            return gen_llbinary(node, flags, size, op_and);
        return gen_binary(node, flags, size, op_and);
    case en_or:
        if (is_ll_expr(node))
            return gen_llbinary(node, flags, size, op_or);
        return gen_binary(node, flags, size, op_or);
    case en_xor:
        if (is_ll_expr(node))
            return gen_llbinary(node, flags, size, op_eor);
        return gen_xbin(node, flags, size, op_eor);
    case en_fmuld:
        return gen_fbinary(node, flags, size, op_fmul);
    case en_fmuls:
        return gen_fsbinary(node, flags, size, op_fmul);
    case en_fdivd:
        return gen_fbinary(node, flags, size, op_fdiv);
    case en_fdivs:
        return gen_fsbinary(node, flags, size, op_fdiv);
    case en_fmodd:
        return gen_fbinary(node, flags, size, op_fmod);
    case en_fmods:
        return gen_fsbinary(node, flags, size, op_fmod);
    case en_faincs:
        return gen_fsaincdec(node, flags, size, op_fadd);
    case en_fadecs:
        return gen_fsaincdec(node, flags, size, op_fsub);
    case en_faincd:
        return gen_faincdec(node, flags, size, op_fadd);
    case en_fadecd:
        return gen_faincdec(node, flags, size, op_fsub);
    case en_mul:
        return gen_mul(node, flags, size, op_muls);
    case en_umul:
        return gen_mul(node, flags, size, op_mulu);
    case en_llmul:
    case en_ullmul:
        ap1 = gen_cpu020_mul64(node, flags);
        if (ap1 != NULL)
            return ap1;
        return gen_llhelper(node, flags, ".llmul");
    case en_div:
        return gen_modiv(node, flags, size, op_divs);
    case en_lldiv:
        return gen_llhelper(node, flags, ".lldivs");
    case en_ulldiv:
        return gen_llhelper(node, flags, ".lldivu");
    case en_udiv:
        return gen_modiv(node, flags, size, op_divu);
    case en_mod:
        return gen_modiv(node, flags, size, op_mods);
    case en_umod:
        return gen_modiv(node, flags, size, op_modu);
    case en_llmod:
        return gen_llhelper(node, flags, ".llmods");
    case en_ullmod:
        return gen_llhelper(node, flags, ".llmodu");
    case en_lsh:
        if (is_ll_expr(node))
            return gen_llshift(node, flags, op_asl);
        return gen_shift(node, flags, size, op_asl);
    case en_rsh:
        if (is_ll_expr(node))
            return gen_llshift(node, flags,
                               node->signedflag ? op_asr : op_lsr);
        /* signedflag 0 => logical (unsigned); else arithmetic (SAS F.3.5). */
        if (node->signedflag == 0)
            return gen_shift(node, flags, size, op_lsr);
        return gen_shift(node, flags, size, op_asr);
    case en_asadd:
        return gen_asadd(node, flags, size, op_add);
    case en_asuadd:
        return gen_asadd(node, flags, size, op_add);  /* TODO - broken */
    case en_assub:
        return gen_asadd(node, flags, size, op_sub);
    case en_asusub:
        return gen_asadd(node, flags, size, op_sub);  /* TODO - broken */
    case en_asand:
        return gen_aslogic(node, flags, size, op_and);
    case en_asor:
        return gen_aslogic(node, flags, size, op_or);
    case en_aseor:
        return gen_aslogic(node, flags, size, op_eor);
    case en_aslsh:
        return gen_asshift(node, flags, size, op_asl);
    case en_asrsh:
        if (node->signedflag == 0)
            return gen_asshift(node, flags, size, op_lsr);
        return gen_asshift(node, flags, size, op_asr);
    case en_asmul:
        return gen_asmul(node, flags, size);
    case en_asumul:
        return gen_asmul(node, flags, size);
    case en_asdiv:
        return gen_asmodiv(node, flags, size, op_divs);
    case en_asudiv:
        return gen_asmodiv(node, flags, size, op_divu);
    case en_asmod:
        return gen_asmodiv(node, flags, size, op_mods);
    case en_asumod:
        return gen_asmodiv(node, flags, size, op_modu);
    case en_assign:
        return gen_assign(node, flags, size);
    case en_ainc:
        return gen_aincdec(node, flags, size, op_add);
    case en_adec:
        return gen_aincdec(node, flags, size, op_sub);
    case en_land:
    case en_lor:
    case en_not:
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
        /*
         * The result register is taken after the branch: if that pushes
         * a live temporary, only the true path pushes it.  Push it here,
         * on both paths, when no data temporary is free.
         */
        if (!data_temp_free()) {
            ap1 = temp_data();
            freeop(ap1);
        }
        /*
         * a < b as a value: Scc / extend / neg (0 or 1), no branches.
         * 68020: scs Dn / extb.l Dn / neg.l Dn.
         */
        /* !x of an integer: tst / seq, as for x == 0 */
        if (node->nodetype == en_not && !is_ll_expr(node->v.p[0])
            && real_size(node->v.p[0]) == 0
            && setcc_op(node->v.p[0]) == op_nop
            && node->v.p[0]->nodetype != en_land
            && node->v.p[0]->nodetype != en_lor
            && node->v.p[0]->nodetype != en_not) {
            int             nsz;

            nsz = test_size(node->v.p[0]);
            if (nsz == 1 || nsz == 2 || nsz == 4) {
                ap1 = gen_expr(node->v.p[0], F_DREG, nsz);
                make_legal(ap1, F_DREG, nsz);
                gen_code(op_tst, nsz, ap1, NULL);
                if (!istemp(ap1)) {
                    freeop(ap1);
                    ap1 = temp_data();  /* one is free: no push */
                }
                op = op_seq;
                goto setcc_value;
            }
        }
        if ((op = setcc_op(node)) != op_nop) {
            gen_compare(node);
            if (fpu_cmp_pending) {      /* fcmp: FScc instead of Scc */
                fpu_cmp_pending = 0;
                op = fpu_cond_op(op, 0);
            }
            ap1 = temp_data();
        setcc_value:
            gen_code(op, 0, ap1, NULL);
            if (cpu020())
                gen_code(op_extb, 4, ap1, NULL);
            else {
                gen_code(op_ext, 2, ap1, NULL);
                gen_code(op_ext, 4, ap1, NULL);
            }
            gen_code(op_neg, 4, ap1, NULL);
            make_legal(ap1, flags, size);
            return ap1;
        }
        lab0 = nextlabel++;
        lab1 = nextlabel++;
        /*
         * && and || skip part of their code: a live temporary pushed
         * there would be pushed on one path only.  Push it here.
         */
        for (ep = node; ep->nodetype == en_not; ep = ep->v.p[0])
            ;
        if (ep->nodetype == en_land || ep->nodetype == en_lor
            || is_llcmp(ep) || is_ll_expr(ep))
            flush_regs();
        falsejp(node, lab0);
        ap1 = temp_data();
        gen_code(op_moveq, 0, make_immed(1L), ap1);
        gen_code(op_bra, 0, make_label(lab1), NULL);
        gen_label(lab0);
        gen_code(op_clr, 4, ap1, NULL);
        gen_label(lab1);
        return ap1;
    case en_cond:
        return gen_hook(node, flags, size);
    case en_void:
        natsize = natural_size(node->v.p[0]);
        ap1 = gen_expr( node->v.p[0], F_ALL | F_NOVALUE, natsize);
        freeop( ap1 );
        ap2 = gen_expr( node->v.p[1], flags, size );
        return( ap2 );
    case en_fcall:
        return gen_fcall(node, flags);
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- uncoded node in gen_expr.\n");
#endif
        return NULL;
    }
    return NULL;
}

int
natural_size(node)

/*
 * return the natural evaluation size of a node.
 */
    struct enode   *node;
{
    int             siz0, siz1;
    struct enode   *ep1;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_assign && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_m_ref)
        return 4;               /* the value of a struct copy: its address */
    switch (node->nodetype) {
    case en_clf:
    case en_cdf:
    case en_f_ref:
    case en_fnegs:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:
    case en_faincs:
    case en_fadecs:
        return 4;
    case en_d_ref:
    case en_cld:
    case en_cfd:
    case en_fnegd:
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:
    case en_faincd:
    case en_fadecd:
        return 8;
    case en_m_ref:
        ep1 = node->v.p[1];
        return (int)ICON16L(ep1->v.i);
        break;
    case en_icon:
        if (node->size == 8)
            return 8;
        /*
         * Value-range size is what HEAD uses for moveq / cmp.b.
         * ~0UL and MEMF_ANY still need a 4-byte store: gen_assign
         * and gen_hook raise the RHS to the destination width.
         */
        if (-128 <= node->v.i && node->v.i <= 127)
            return 1;
        if (-32767 <= node->v.i && node->v.i <= 32767)
            return 2;
        return 4;
    case en_tempref:
        if (node->size == 1 || node->size == 2)
            return node->size;      /* char/short register variable */
        return 4;
    case en_fcall:
        if (node->size >= 8 && !FC_ADDR(node))
            return 8;
        /* fall through */
    case en_labcon:
    case en_nacon:
    case en_autocon:
    case en_l_ref:
    case en_ul_ref:
    case en_cbl:
    case en_cwl:
    case en_cdl:
    case en_cfl:
    case en_llcl:
    case en_llcul:
        return 4;
    case en_ll_ref:
    case en_ull_ref:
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
    case en_cbll:
    case en_cwll:
    case en_clll:
    case en_cull:
        return 8;
    case en_b_ref:
    case en_ub_ref:
        return 1;
    case en_cbw:
    case en_w_ref:
    case en_uw_ref:
        return 2;
    case en_not:
        siz0 = natural_size(node->v.p[0]);
        return siz0 > 4 ? 4 : siz0;     /* !double is an int */
    case en_compl:
    case en_uminus:
    case en_assign:
    case en_ainc:
    case en_adec:
        return natural_size(node->v.p[0]);
    case en_add:
    case en_sub:
    case en_mul:
    case en_div:
    case en_mod:
    case en_uadd:
    case en_usub:
    case en_umul:
    case en_udiv:
    case en_umod:
    case en_and:
    case en_or:
    case en_xor:
    case en_lsh:
    case en_rsh:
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
    case en_land:
    case en_lor:
    case en_asadd:
    case en_assub:
    case en_asuadd:
    case en_asusub:
    case en_asmul:
    case en_asdiv:
    case en_asmod:
    case en_asumul:
    case en_asudiv:
    case en_asumod:
    case en_asand:
    case en_asor:
    case en_aseor:
    case en_aslsh:
    case en_asrsh:
        siz0 = natural_size(node->v.p[0]);
        siz1 = natural_size(node->v.p[1]);
        if (siz1 > siz0)
            siz0 = siz1;
        /*
         * Shifts/logics are after integer promotion: never .b/.w from a
         * small en_icon natural_size (see gen_shift asl.b on 1U<<31).
         */
        if (node->nodetype == en_lsh || node->nodetype == en_rsh
            || node->nodetype == en_aslsh || node->nodetype == en_asrsh) {
            if (siz0 < 4)
                siz0 = 4;
        }
        /*
         * Constant arithmetic the optimizer left unfolded (results past
         * +-32K are kept for (d16,An) reasons) has an int result, not the
         * width of its operands: 256UL * 1024 sized 2 was stored as
         * move.w, so Benchwork's CORPUS_SIZE became 0.
         */
        if (siz0 < 4 && node->v.p[0] != NULL && node->v.p[1] != NULL
            && node->v.p[0]->nodetype == en_icon
            && node->v.p[1]->nodetype == en_icon)
            siz0 = 4;
        /*
         * A comparison, && or || is an int whatever its operands: with
         * double or long long operands siz0 was 8, and long r = (x < y)
         * stored the 0/1 as a 64-bit pair and read back its high word, 0.
         * Narrow widths stay: gen_compare compares at them.
         */
        if (siz0 > 4)
            switch (node->nodetype) {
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
            case en_land:
            case en_lor:
                siz0 = 4;
                break;
            }
        return siz0;
    case en_cond:
        /*
         * c ? a : b is as wide as its wider arm.  Taking only the false
         * arm made (j > d) ? j - d : 0 a byte (lha's update_dict).
         */
        ep1 = node->v.p[1];
        if (ep1 != NULL && ep1->nodetype == en_void) {
            siz0 = natural_size(ep1->v.p[0]);
            siz1 = natural_size(ep1->v.p[1]);
            return siz1 > siz0 ? siz1 : siz0;
        }
        return natural_size(ep1);
    case en_void:
        return natural_size(node->v.p[1]);
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- natural size error.\n" );
#endif
        break;
    }
    return 0;
}

/*
 * 8 for a double-valued node, 4 for a float-valued one, else 0.
 */
int
real_size(node)
    struct enode   *node;
{
    int             siz;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_d_ref:
    case en_cld:
    case en_cfd:
    case en_fnegd:
    case en_faddd:
    case en_fsubd:
    case en_fmuld:
    case en_fdivd:
    case en_fmodd:
    case en_faincd:
    case en_fadecd:
    case en_fcon:
        return 8;
    case en_f_ref:
    case en_clf:
    case en_cdf:
    case en_fnegs:
    case en_fadds:
    case en_fsubs:
    case en_fmuls:
    case en_fdivs:
    case en_fmods:
    case en_faincs:
    case en_fadecs:
        return 4;
    case en_fcall:
        if (node->signedflag == FC_FLT)
            return 4;
        return (node->size >= 8 && !FC_ADDR(node)) ? 8 : 0;
    case en_cond:               /* its arms, in an en_void or en_else */
        if (node->v.p[1] == NULL || is_ll_expr(node))
            return 0;
        siz = real_size(node->v.p[1]->v.p[0]);
        return siz != 0 ? siz : real_size(node->v.p[1]->v.p[1]);
    case en_assign:
        return real_size(node->v.p[0]);
    case en_void:
        return real_size(node->v.p[1]);
    }
    return 0;
}

/*
 * Truth test of a float or double: Z set when it is +0 or -0 (NaN and
 * everything else are true).  The sign bit is shifted out of the high
 * word, then the low word of a double is or-ed in.
 */
static void
gen_realtest(node, rsize)
    struct enode   *node;
    int             rsize;
{
    struct amode   *ap, *apt, *ad;

    if (rsize == 8) {
        if (node->nodetype == en_d_ref) {
            ap = gen_expr(node, F_MEM | F_IMMED, 8);
            make_legal(ap, F_MEM | F_IMMED, 8);
        }
        else {
            ap = gen_expr(node, F_FREG | F_MEM, 8);
            make_legal(ap, F_FREG | F_MEM, 8);
        }
        if (ap->mode == am_freg)
            ap = check_float(ap);
        validate(ap);
        ad = temp_data();
        gen_code(op_move, 4, ap, ad);
        gen_code(op_add, 4, ad, ad);
        apt = make_delta(copy_addr(ap), 4);
        gen_code(op_or, 4, apt, ad);
    }
    else {
        ap = gen_expr(node, F_ALL, 4);
        make_legal(ap, F_ALL, 4);
        validate(ap);
        ad = temp_data();
        gen_code(op_move, 4, ap, ad);
        gen_code(op_add, 4, ad, ad);
    }
    freeop(ad);
    freeop(ap);
}

/*
 * Signedness of a narrow operand as gen_expr loads it: 1 signed, 0
 * unsigned, -1 a constant, 2 anything else (left at its own width).
 */
static int
cmp_operand_sign(ep)
    struct enode   *ep;
{
    switch (ep->nodetype) {
    case en_b_ref:
    case en_w_ref:
        return 1;
    case en_ub_ref:
    case en_uw_ref:
        return 0;
    case en_tempref:
        if (ep->size == 1 || ep->size == 2)
            return ep->signedflag ? 1 : 0;
        return 2;
    case en_icon:
        return -1;
    case en_assign:                     /* has the type of its lvalue */
        return cmp_operand_sign(ep->v.p[0]);
    }
    return 2;
}

/* a constant in the range of a narrow operand of that signedness */
static int
cmp_icon_in(v, sign, width)
    long            v;
    int             sign, width;
{
    if (sign)
        return width == 1 ? (v >= -128L && v <= 127L)
                          : (v >= -32768L && v <= 32767L);
    return width == 1 ? (v >= 0L && v <= 255L) : (v >= 0L && v <= 65535L);
}

/*
 * How a &, |, ^, ?: ... evaluated at width 1 or 2 widens to its int value:
 * 1 by sign, 0 by zeros, -1 all constants, 2 neither (its operands differ,
 * or a constant does not fit: u & -65), so it needs the full width.
 */
static int
logic_sign(ep, width)
    struct enode   *ep;
    int             width;
{
    int             s0, s1;
    struct enode   *e0, *e1;

    switch (ep->nodetype) {
    case en_assign:
    case en_ainc:
    case en_adec:                       /* has the type of its lvalue */
        return logic_sign(ep->v.p[0], width);
    case en_void:
        return logic_sign(ep->v.p[1], width);
    case en_cond:
        ep = ep->v.p[1];                /* the arms */
        if (ep == NULL || ep->nodetype != en_void)
            return 2;
        break;
    case en_and:
    case en_or:
    case en_xor:
        break;
    default:
        return cmp_operand_sign(ep);
    }
    e0 = ep->v.p[0];
    e1 = ep->v.p[1];
    s0 = logic_sign(e0, width);
    s1 = logic_sign(e1, width);
    if (s0 == -1 && s1 == -1)
        return 2;
    if (s0 == -1)
        return (s1 != 2 && cmp_icon_in(e0->v.i, s1, width)) ? s1 : 2;
    if (s1 == -1)
        return (s0 != 2 && cmp_icon_in(e1->v.i, s0, width)) ? s0 : 2;
    return s0 == s1 ? s0 : 2;
}

/*
 * A byte / word compare is only right when the narrow operands' own
 * signedness matches the compare (0 <= u with u an unsigned char in a
 * register became cmp.b / bgt, false for u >= 128), they agree with each
 * other, and a constant is in their range.
 */
static int
cmp_narrow_ok(node)
    struct enode   *node;
{
    int             s0, s1, width, uns, eq;

    s0 = cmp_operand_sign(node->v.p[0]);
    s1 = cmp_operand_sign(node->v.p[1]);
    width = natural_size(node);
    /*
     * A computed operand (~u, a + b) is an int in C: its low byte or
     * word alone does not order or equal it (~(unsigned short)u < u).
     */
    if (s0 == 2 || s1 == 2)
        return width == 4;
    eq = node->nodetype == en_eq || node->nodetype == en_ne;
    uns = node->nodetype == en_ult || node->nodetype == en_ugt
        || node->nodetype == en_ule || node->nodetype == en_uge;
    if (s0 >= 0 && s1 >= 0 && s0 != s1)
        return 0;
    if (s0 < 0 && s1 >= 0 && !cmp_icon_in(node->v.p[0]->v.i, s1, width))
        return 0;
    if (s1 < 0 && s0 >= 0 && !cmp_icon_in(node->v.p[1]->v.i, s0, width))
        return 0;
    if (eq)
        return 1;
    if (s0 >= 0 && s0 == uns)
        return 0;       /* signed operand, unsigned compare or vice versa */
    if (s1 >= 0 && s1 == uns)
        return 0;
    return 1;
}

/*
 * gen_compare: may the en_cbl (width 1) / en_cwl (width 2) operand ext of
 * compare cmp be compared at its source width?
 */
static int
cmp_strip_ok(cmp, ext, width)
    struct enode   *cmp, *ext;
    int             width;
{
    int             uns;

    if (ext->nodetype != (width == 1 ? en_cbl : en_cwl))
        return 0;
    if (natural_size(ext->v.p[0]) != width)
        return 0;
    /* (char) u with u unsigned char: the cast changes the value */
    if (cmp_operand_sign(ext->v.p[0]) != (ext->signedflag ? 1 : 0))
        return 0;
    switch (cmp->nodetype) {
    case en_eq:
    case en_ne:
        return 1;
    case en_ult:
    case en_ugt:
    case en_ule:
    case en_uge:
        uns = 1;
        break;
    default:
        uns = 0;
        break;
    }
    return ext->signedflag ? !uns : uns;
}

/* other is a constant in the range of ext's narrow value */
static int
cmp_const_fits(ext, other, width)
    struct enode   *ext, *other;
    int             width;
{
    long            v;

    if (other->nodetype != en_icon)
        return 0;
    v = other->v.i;
    if (ext->signedflag)
        return width == 1 ? (v >= -128L && v <= 127L)
                          : (v >= -32768L && v <= 32767L);
    return width == 1 ? (v >= 0L && v <= 127L) : (v >= 0L && v <= 32767L);
}

/* a constant, register variable or scalar variable: no side effects */
static int
cmp_simple(node)
    struct enode   *node;
{
    struct enode   *a;

    switch (node->nodetype) {
    case en_icon: case en_tempref:
        return 1;
    case en_b_ref: case en_ub_ref: case en_w_ref: case en_uw_ref:
    case en_l_ref: case en_ul_ref:
        a = node->v.p[0];
        return a != NULL && (a->nodetype == en_autocon
                             || a->nodetype == en_nacon
                             || a->nodetype == en_tempref);
    case en_cbl: case en_cwl:
        return cmp_simple(node->v.p[0]);
    }
    return 0;
}

void
gen_compare(node)

/*
 * generate code to do a comparison of the two operands of node.
 */
    struct enode   *node;
{
    struct amode   *ap1, *ap2;
    int             size, flags;

    /*
     * Compare at the operands' own width when that gives the same answer
     * as the 32-bit compare: the extension's signedness must match the
     * compare's (any for == and !=), the extended value must really be
     * that narrow (a cast can put en_cbl over a long), and a constant must
     * be in the extended value's range ((unsigned char)x == -1 is false).
     */
    if (cmp_strip_ok(node, node->v.p[0], 1)) {
        if (node->v.p[1]->nodetype == en_cbl) {
            if (cmp_strip_ok(node, node->v.p[1], 1)
                && node->v.p[1]->signedflag == node->v.p[0]->signedflag) {
                node->v.p[0] = node->v.p[0]->v.p[0];
                node->v.p[1] = node->v.p[1]->v.p[0];
            }
        }
        else if (cmp_const_fits(node->v.p[0], node->v.p[1], 1)) {
            node->v.p[0] = node->v.p[0]->v.p[0];
        }
    }

    if (cmp_strip_ok(node, node->v.p[1], 1)
        && cmp_const_fits(node->v.p[1], node->v.p[0], 1)) {
        node->v.p[1] = node->v.p[1]->v.p[0];
    }

    if (cmp_strip_ok(node, node->v.p[0], 2)) {
        if (node->v.p[1]->nodetype == en_cwl) {
            if (cmp_strip_ok(node, node->v.p[1], 2)
                && node->v.p[1]->signedflag == node->v.p[0]->signedflag) {
                node->v.p[0] = node->v.p[0]->v.p[0];
                node->v.p[1] = node->v.p[1]->v.p[0];
            }
        }
        else if (cmp_const_fits(node->v.p[0], node->v.p[1], 2)) {
            node->v.p[0] = node->v.p[0]->v.p[0];
        }
    }

    if (cmp_strip_ok(node, node->v.p[1], 2)
        && cmp_const_fits(node->v.p[1], node->v.p[0], 2)) {
        node->v.p[1] = node->v.p[1]->v.p[0];
    }

    /*
     * x == f(): call first (C leaves the order open), so x need not be
     * held across the call - it was pushed and popped round it.  Only
     * == and !=: the caller has already chosen its branch.
     */
    if ((node->nodetype == en_eq || node->nodetype == en_ne)
        && node->v.p[1]->nodetype == en_fcall && cmp_simple(node->v.p[0])) {
        struct enode   *t;

        t = node->v.p[0];
        node->v.p[0] = node->v.p[1];
        node->v.p[1] = t;
    }

    size = natural_size(node);
    if (size < 4 && !cmp_narrow_ok(node))
        size = 4;

    /*
     * Floating: .FScmp/.FDcmp leave -1/0/1 in D0, or 2 when either side
     * is a NaN (unordered).  2 makes ==, <, <= false and != true under
     * the signed branches, taken or inverted.  For > and >= compare the
     * other way round and negate: unordered is then -2, so > and >= are
     * false and their inverses true, as C requires.
     */
    if ((real_size(node->v.p[0]) != 0 || real_size(node->v.p[1]) != 0)
        && fpu_on()) {
        /* fcmp; the caller's branch becomes the matching FBcc / FScc */
        fpu_compare(node, (real_size(node->v.p[0]) == 4
                           || real_size(node->v.p[1]) == 4) ? FP_S : FP_D);
        return;
    }
    if (real_size(node->v.p[0]) != 0 || real_size(node->v.p[1]) != 0) {
        struct enode   *fnode;
        int             flip;

        flip = (node->nodetype == en_gt || node->nodetype == en_ge);
        fnode = flip ? makenode(node->nodetype, node->v.p[1], node->v.p[0])
                     : node;
        if (real_size(node->v.p[0]) == 4 || real_size(node->v.p[1]) == 4)
            ap1 = gen_fsbinary(fnode, F_DREG, 4, op_cmp);
        else
            ap1 = gen_fbinary(fnode, F_FREG, 8, op_cmp);
        freeop(ap1);
        /*
         * .FDcmp / .FScmp end with tst.l D0 and neg.l sets the flags too,
         * so the branch follows directly (only a pop into A0 comes between,
         * which leaves the flags alone).
         */
        if (flip)
            gen_code(op_neg, 4, makedreg((enum e_am) 0), NULL);
    }
    else if (size <= 4) {
        flags = F_AREG | F_DREG | F_IMMED | F_MEM;
        ap1 = gen_expr(node->v.p[0], F_DREG, size);
        make_legal(ap1, F_DREG, size);
        ap2 = gen_expr(node->v.p[1], flags, size);
        make_legal(ap2, flags, size);
        validate(ap1);
        gen_code(op_cmp, size, ap1, ap2);
        freeop(ap2);
        freeop(ap1);
    }
    else {
        ap1 = gen_fbinary(node, F_FREG, size, op_cmp);
        freeop(ap1);
        gen_code(op_cmp, 4, make_immed((long) 0), makedreg((enum e_am) 0));
    }
}


/*
 * Width at which to test a value against zero.  natural_size gives
 * arithmetic on narrow operands a narrow width, but C computes it in int:
 * !(-128 * u) tested only the low byte of u << 7 and called 256 false.
 */
static int
test_size(node)
    struct enode   *node;
{
    int             siz;

    siz = natural_size(node);
    if (siz >= 4)
        return siz;
    switch (node->nodetype) {
    case en_add:
    case en_sub:
    case en_uadd:
    case en_usub:
    case en_mul:
    case en_umul:
    case en_div:
    case en_udiv:
    case en_mod:
    case en_umod:
    case en_lsh:
    case en_rsh:
    case en_uminus:
    case en_compl:
        return 4;
    }
    return siz;
}

/* the constant an arm of ?: ends in, after its comma prefixes */
static int
cj_arm_const(arm, k)
    struct enode   *arm;
    long           *k;
{
    while (arm != NULL && arm->nodetype == en_void)
        arm = arm->v.p[1];
    if (arm == NULL || arm->nodetype != en_icon)
        return 0;
    *k = arm->v.i;
    return 1;
}

/* the value node at the end of a comma chain */
static struct enode *
cj_final(node)
    struct enode   *node;
{
    while (node != NULL && node->nodetype == en_void)
        node = node->v.p[1];
    return node;
}

/* evaluate the comma prefixes of an arm for their effects */
static void
cj_arm_prefix(arm)
    struct enode   *arm;
{
    struct amode   *ap;

    while (arm != NULL && arm->nodetype == en_void) {
        if (arm->v.p[0] != NULL) {
            ap = gen_expr(arm->v.p[0], F_ALL | F_NOVALUE,
                          natural_size(arm->v.p[0]));
            freeop(ap);
        }
        arm = arm->v.p[1];
    }
}

/*
 * c ? (x, k1) : (y, k2) as a condition (alone, under !, or compared
 * with == / != against a constant): branch on each arm's known truth,
 * not on a 0 / 1 value made and tested.  Inlined helpers return so.
 * sense 1 jumps to label when true, 0 when false.  1 if done.
 */
static int
cond_jump(node, sense, label)
    struct enode   *node;
    int             sense, label;
{
    struct enode   *c, *a1, *a2, *pre;
    long            k1, k2, kk;
    int             mode, t1, t2, lab_else, lab_end;

    mode = 0;       /* 0: != 0, 1: == kk, 2: != kk */
    kk = 0;
    if (node->nodetype == en_not) {
        node = node->v.p[0];
        mode = 1;
    }
    else if (node->nodetype == en_eq || node->nodetype == en_ne) {
        if (node->v.p[1] != NULL && node->v.p[1]->nodetype == en_icon
            && cj_final(node->v.p[0]) != NULL
            && cj_final(node->v.p[0])->nodetype == en_cond) {
            kk = node->v.p[1]->v.i;
            mode = node->nodetype == en_eq ? 1 : 2;
            node = node->v.p[0];
        }
        else if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_icon
                 && cj_final(node->v.p[1]) != NULL
                 && cj_final(node->v.p[1])->nodetype == en_cond) {
            kk = node->v.p[0]->v.i;
            mode = node->nodetype == en_eq ? 1 : 2;
            node = node->v.p[1];
        }
        else
            return 0;
    }
    /* (a, b, c ? x : y): an inlined call's argument stores come first */
    pre = node;
    node = cj_final(node);
    if (node == NULL || node->nodetype != en_cond || is_ll_expr(node)
        || real_size(node) != 0 || node->v.p[1] == NULL
        || node->v.p[1]->nodetype != en_void)
        return 0;
    c = node->v.p[0];
    a1 = node->v.p[1]->v.p[0];
    a2 = node->v.p[1]->v.p[1];
    if (!cj_arm_const(a1, &k1) || !cj_arm_const(a2, &k2))
        return 0;
    if (mode == 0) {
        t1 = k1 != 0;
        t2 = k2 != 0;
    }
    else if (mode == 1) {
        t1 = k1 == kk;
        t2 = k2 == kk;
    }
    else {
        t1 = k1 != kk;
        t2 = k2 != kk;
    }
    lab_else = nextlabel++;
    lab_end = nextlabel++;
    cj_arm_prefix(pre);
    falsejp(c, lab_else);
    cj_arm_prefix(a1);
    gen_code(op_bra, 0, make_label(t1 == sense ? label : lab_end), NULL);
    gen_label(lab_else);
    cj_arm_prefix(a2);
    if (t2 == sense)
        gen_code(op_bra, 0, make_label(label), NULL);
    gen_label(lab_end);
    return 1;
}

/*
 * The branch after gen_compare: Bcc, or after an fcmp the FBcc with the
 * same meaning (negated: falsejp's inverse branch, true for NaNs).
 */
static void
cmp_jump(op, label, negated)
    enum e_op       op;
    int             label, negated;
{
    if (fpu_cmp_pending) {
        fpu_cmp_pending = 0;
        op = fpu_cond_op(op, negated);
    }
    gen_code(op, 0, make_label(label), NULL);
}

void
truejp(node, label)

/*
 * generate a jump to label if the node passed evaluates to a true condition.
 */
    struct enode   *node;
    int             label;
{
    struct amode   *ap1;
    int             siz1;
    int             lab0;

    if (node == NULL)
        return;
    if (cond_jump(node, 1, label))
        return;
    if (is_llcmp(node)) {
        ll_cmpjump(node, (enum e_node) node->nodetype, label);
        return;
    }
    if (is_ll_expr(node)) {
        ll_testjump(node, 1, label);
        return;
    }
    switch (node->nodetype) {
    case en_icon:       /* known: x && 0, 1 && x */
        if (node->v.i != 0)
            gen_code(op_bra, 0, make_label(label), NULL);
        break;
    case en_eq:
        gen_compare(node);
        cmp_jump(op_beq, label, 0);
        break;
    case en_ne:
        gen_compare(node);
        cmp_jump(op_bne, label, 0);
        break;
    case en_lt:
        gen_compare(node);
        cmp_jump(op_blt, label, 0);
        break;
    case en_le:
        gen_compare(node);
        cmp_jump(op_ble, label, 0);
        break;
    case en_gt:
        gen_compare(node);
        cmp_jump(op_bgt, label, 0);
        break;
    case en_ge:
        gen_compare(node);
        cmp_jump(op_bge, label, 0);
        break;
    case en_ult:
        gen_compare(node);
        cmp_jump(op_bcs, label, 0);
        break;
    case en_ule:
        gen_compare(node);
        cmp_jump(op_bls, label, 0);
        break;
    case en_ugt:
        gen_compare(node);
        cmp_jump(op_bhi, label, 0);
        break;
    case en_uge:
        gen_compare(node);
        cmp_jump(op_bcc, label, 0);
        break;
    case en_land:
        lab0 = nextlabel++;
        falsejp(node->v.p[0], lab0);
        truejp(node->v.p[1], label);
        gen_label(lab0);
        break;
    case en_lor:
        truejp(node->v.p[0], label);
        truejp(node->v.p[1], label);
        break;
    case en_not:
        falsejp(node->v.p[0], label);
        break;
    default:
        if ((siz1 = real_size(node)) != 0) {
            gen_realtest(node, siz1);
            gen_code(op_bne, 0, make_label(label), NULL);
            break;
        }
        siz1 = test_size(node);
        ap1 = gen_expr(node, F_DREG, siz1);
        make_legal(ap1, F_DREG, siz1);
        gen_code(op_tst, siz1, ap1, NULL);
        freeop(ap1);
        gen_code(op_bne, 0, make_label(label), NULL);
        break;
    }
}

void
falsejp(node, label)

/*
 * generate code to execute a jump to label if the expression passed is
 * false.
 */
    struct enode   *node;
    int             label;
{
    struct amode   *ap;
    int             siz1;
    int             lab0;

    if (node == NULL)
        return;
    if (cond_jump(node, 0, label))
        return;
    if (is_llcmp(node)) {
        ll_cmpjump(node, ll_cmp_invert((enum e_node) node->nodetype),
                   label);
        return;
    }
    if (is_ll_expr(node)) {
        ll_testjump(node, 0, label);
        return;
    }
    switch (node->nodetype) {
    case en_icon:       /* known: x && 0, 1 && x */
        if (node->v.i == 0)
            gen_code(op_bra, 0, make_label(label), NULL);
        break;
    case en_eq:
        gen_compare(node);
        cmp_jump(op_bne, label, 1);
        break;
    case en_ne:
        gen_compare(node);
        cmp_jump(op_beq, label, 1);
        break;
    case en_lt:
        gen_compare(node);
        cmp_jump(op_bge, label, 1);
        break;
    case en_le:
        gen_compare(node);
        cmp_jump(op_bgt, label, 1);
        break;
    case en_gt:
        gen_compare(node);
        cmp_jump(op_ble, label, 1);
        break;
    case en_ge:
        gen_compare(node);
        cmp_jump(op_blt, label, 1);
        break;
    case en_ult:
        gen_compare(node);
        cmp_jump(op_bcc, label, 1);
        break;
    case en_ule:
        gen_compare(node);
        cmp_jump(op_bhi, label, 1);
        break;
    case en_ugt:
        gen_compare(node);
        cmp_jump(op_bls, label, 1);
        break;
    case en_uge:
        gen_compare(node);
        cmp_jump(op_bcs, label, 1);
        break;
    case en_land:
        falsejp(node->v.p[0], label);
        falsejp(node->v.p[1], label);
        break;
    case en_lor:
        lab0 = nextlabel++;
        truejp(node->v.p[0], lab0);
        falsejp(node->v.p[1], label);
        gen_label(lab0);
        break;
    case en_not:
        truejp(node->v.p[0], label);
        break;
    default:
        if ((siz1 = real_size(node)) != 0) {
            gen_realtest(node, siz1);
            gen_code(op_beq, 0, make_label(label), NULL);
            break;
        }
        siz1 = test_size(node);
        ap = gen_expr(node, F_DREG, siz1);
        make_legal(ap, F_DREG, siz1);
        gen_code(op_tst, siz1, ap, NULL);
        freeop(ap);
        gen_code(op_beq, 0, make_label(label), NULL);
        break;
    }
}
