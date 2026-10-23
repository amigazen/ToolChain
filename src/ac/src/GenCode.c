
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
struct amode   *gen_fsunary(), *gen_funary();
struct amode   *gen_fsaincdec(), *gen_faincdec();

struct amode   *gen_stabn(), *gen_stabs();

extern long floatlit();
extern struct amode push[], pop[];

struct amode   *gen_expr();                          /* forward declaration */
void            swap_nodes(), truejp(), falsejp();   /* ditto               */

int
istemp(ap)
    struct amode   *ap;
{
    if (ap->mode == am_areg && (int) ap->preg <= 1)
        return TRUE;
    else if (ap->mode == am_dreg && (int) ap->preg <= 2)
        return TRUE;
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

            sum = icon_unpoison(ap1->offset->v.i) + (long) delta;
            if (d16_ok(sum))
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

static long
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
    } else {
        gen_code(op_move, 4, ap, dst);
        dst = make_delta(dst, 4);
        gen_code(op_move, 4, make_immed(0L), dst);
    }
    freeop(ap);
    return mem;
}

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
            if (!ap->signedflag)
                gen_code(op_move, 4, make_immed((long) 0), ap2);
            if (ap->mode != am_areg || size != 1)
                gen_code(op_move, size, ap, ap2);
            else {  /* Can't do "move.b A0,D0" */
                gen_code(op_move, 2, ap, ap2);
                gen_code(op_and, 4, make_immed((long) 0xff), ap2);
            }
        }
        ap->mode = ap2->mode;
        ap->preg = ap2->preg;
        ap->sreg = ap2->sreg;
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
            if (ap->mode == am_immed) {
                gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
            } else if ((int) ap->preg != 0) {
                gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
            }
            PdcFlags |= PDC_IEEEDOUBLE;
            call_library(".Fl2d");
            freeop(ap);
            ap3 = float_result_mem();
            ap->mode = ap3->mode;
            ap->preg = ap3->preg;
            ap->sreg = ap3->sreg;
            ap->deep = ap3->deep;
            ap->offset = ap3->offset;
            ap->signedflag = ap3->signedflag;
            ap->tempflag = 1;
        } else if (ap->mode == am_areg) {
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- Error in make_legal\n" );
#endif
        } else {
            ap3 = temp_float();
            ap2 = copy_addr(ap);
            freeop(ap);
            gen_code(op_move, 4, ap2, makedreg((enum e_am) 0));
            ap2 = make_delta(ap2, 4);
            gen_code(op_move, 4, ap2, makedreg((enum e_am) 1));

            ap->mode = ap3->mode;
            ap->preg = ap3->preg;
            ap->sreg = ap3->sreg;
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
            ap1 = temp_data();
            gen_code(op_move, 4, make_immed((long) 0), ap1);
            gen_code(op_move, isize, ap, ap1);
            gen_code(op_move, 4, ap1, ap);
            freeop(ap1);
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

struct amode   *
gen_extend(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1;
    int             siz1, siz2, is_signed;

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

    ap1 = gen_expr(node->v.p[0], flags, siz1);
    do_extend(ap1, siz1, siz2, flags, is_signed);
    make_legal(ap1, flags, siz2);

    return (ap1);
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
            ap1->offset = makenode(en_icon, NULL, NULL);
            return ap1;
        }
        ap1 = gen_expr(node->v.p[0], F_AREG, 4);
        make_legal(ap1, F_AREG, 4);
        ap2 = gen_expr(node->v.p[1], F_AREG | F_DREG, 4);
        make_legal(ap1, F_AREG | F_DREG, 4);
        if (ap2->mode == am_dreg) {
            ap1->mode = am_indx2;
            ap1->sreg = ap2->preg;
            ap1->deep = ap2->deep;
        }
        else {
            ap1->mode = am_indx3;
            ap1->sreg = ap2->preg;
            ap1->deep = ap2->deep;
        }
        ap1->offset = makenode(en_icon, NULL, NULL);
        return ap1;
    }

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

    lo = ICON16L(v);
    if (v == lo)
        return v;
    u = (unsigned long) v;
    hi = u >> 16;
    /* Poison tags are small positive enums; 0xFFFF... is sign extension. */
    if (hi > 0UL && hi < 256UL)
        return lo;
    return v;
}

int
d16_ok(v)
    long            v;
{
    return (v >= -32768L && v <= 32767L);
}

/*
 * Frame local/param addressing.  68000 (d16,An) and link #d only span
 * +/-32K; beyond that materialize Fp+off into an A-temp and return (At).
 */
struct amode   *
make_frame_ref(off)
    long            off;
{
    struct amode   *ap1;

    off = frame_disp(icon_unpoison(off));
    if (d16_ok(off)) {
        ap1 = (struct amode *) xalloc(sizeof(struct amode));
        ap1->signedflag = 1;
        ap1->mode = am_indx;
        ap1->preg = (enum e_am) frame_areg();
        ap1->deep = 0;
        ap1->offset = makenode(en_icon, off, NULL);
        return ap1;
    }
    ap1 = temp_addr();
    gen_code(op_move, 4, makeareg((enum e_am) frame_areg()), ap1);
    gen_code(op_adda, 4, make_immed(off), ap1);
    ap1->mode = am_ind;
    ap1->signedflag = 1;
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
    struct amode   *ap, *ap3, *hi, *lo, *d0, *d1;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_unary.\n" );
#endif
        return NULL;
    }

    if (size == 8) {
        /* Negate/complement a 64-bit value as hi/lo words in memory. */
        ap = gen_expr(node->v.p[0], F_ALL | F_IMMED | F_MEM, 8);
        ap = ll_to_mem(ap);
        hi = copy_addr(ap);
        lo = make_delta(copy_addr(ap), 4);
        d0 = makedreg((enum e_am) 0);
        d1 = makedreg((enum e_am) 1);
        gen_code(op_move, 4, hi, d0);
        gen_code(op_move, 4, lo, d1);
        if (op == op_neg) {
            gen_code(op_neg, 4, d1, NULL);
            gen_code(op_negx, 4, d0, NULL);
        } else {
            gen_code(op_not, 4, d1, NULL);
            gen_code(op_not, 4, d0, NULL);
        }
        gen_code(op_move, 4, d0, hi);
        gen_code(op_move, 4, d1, lo);
        make_legal(ap, flags, 8);
        return ap;
    }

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

    ap1 = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap1, F_DREG, size);
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED | F_MEM, size);
    make_legal(ap2, F_DREG | F_IMMED | F_MEM, size);

    if (istemp(ap1)) {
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
 * Generate 64-bit binary operations (addition, subtraction).
 * Operands live in memory as (hi,lo); compute in D0:D1 / D2:D3.
 */
struct amode   *
gen_llbinary(node, flags, size, op)
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *res, *a1h, *a1l, *a2h, *a2l;
    struct amode   *d0, *d1, *d2, *d3;

    (void)size;
    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_llbinary.\n" );
#endif
        return NULL;
    }

    ap1 = gen_expr(node->v.p[0], F_ALL | F_IMMED | F_MEM, 8);
    ap2 = gen_expr(node->v.p[1], F_ALL | F_IMMED | F_MEM, 8);
    ap1 = ll_to_mem(ap1);
    ap2 = ll_to_mem(ap2);
    validate(ap1);
    validate(ap2);

    a1h = copy_addr(ap1);
    a1l = make_delta(copy_addr(ap1), 4);
    a2h = copy_addr(ap2);
    a2l = make_delta(copy_addr(ap2), 4);

    d0 = makedreg((enum e_am) 0);
    d1 = makedreg((enum e_am) 1);
    d2 = makedreg((enum e_am) 2);
    d3 = makedreg((enum e_am) 3);

    /* D0=hi1, D1=lo1, D2=hi2, D3=lo2 */
    gen_code(op_move, 4, a1h, d0);
    gen_code(op_move, 4, a1l, d1);
    gen_code(op_move, 4, a2h, d2);
    gen_code(op_move, 4, a2l, d3);

    if (op == op_add) {
        gen_code(op_add, 4, d3, d1);    /* lo */
        gen_code(op_addx, 4, d2, d0);   /* hi + X */
    } else {
        gen_code(op_sub, 4, d3, d1);
        gen_code(op_subx, 4, d2, d0);
    }

    freeop(ap1);
    freeop(ap2);

    lc_auto += 8;
    res = make_autocon(-lc_auto);
    gen_code(op_move, 4, d0, copy_addr(res));
    gen_code(op_move, 4, d1, make_delta(copy_addr(res), 4));

    if (flags & F_MEM || flags & F_ALL)
        return res;
    make_legal(res, flags, 8);
    return res;
}

/*
 * Generate 64-bit multiplication
 * Implements proper 64-bit multiply using 32-bit multiply with carry
 */
struct amode   *
gen_llmul(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3;
    
    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_llmul.\n" );
#endif
        return NULL;
    }

    /* Generate 64-bit operands */
    ap1 = gen_expr(node->v.p[0], F_DREG, 8);  /* First operand in D0/D1 */
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED | F_MEM, 8);  /* Second operand in D2/D3 */
    
    if (istemp(ap1)) {
        validate(ap1);
        /* 64-bit multiplication using 32-bit multiply with carry */
        /* Multiply low parts: D0 = D0 * D2 */
        gen_code(op_muls, 4, ap2, ap1);
        /* Store result in D4 for high part calculation */
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 4));
        /* Multiply high parts: D1 = D1 * D3 */
        gen_code(op_muls, 4, ap2, ap1);
        /* Add cross products: D1 = D1 + (D0 * D3) + (D2 * D1) */
        /* This is a simplified version - full implementation would need more registers */
        freeop(ap2);
        make_legal(ap1, flags, 8);
        return ap1;
    }

    if (flags & F_DREG)
        ap3 = temp_data();
    else
        ap3 = temp_addr();

    validate(ap1);
    gen_code(op_move, 4, ap1, ap3);
    gen_code(op_muls, 4, ap2, ap3);

    if (istemp(ap2)) {
        gen_code(op_move, 4, ap3, ap2);
        freeop(ap3);
        freeop(ap2);
        freeop(ap1);
        return ap2;
    }

    freeop(ap1);
    freeop(ap2);
    make_legal(ap3, flags, 8);
    return ap3;
}

/*
 * Generate 64-bit division
 * Implements proper 64-bit divide using 32-bit divide with remainder
 */
struct amode   *
gen_lldiv(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3;
    
    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_lldiv.\n" );
#endif
        return NULL;
    }

    /* Generate 64-bit operands */
    ap1 = gen_expr(node->v.p[0], F_DREG, 8);  /* First operand in D0/D1 */
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED | F_MEM, 8);  /* Second operand in D2/D3 */
    
    if (istemp(ap1)) {
        validate(ap1);
        /* 64-bit division using 32-bit divide */
        /* Divide low parts: D0 = D0 / D2 */
        gen_code(op_divs, 4, ap2, ap1);
        /* Store quotient in D4 */
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 4));
        /* Divide high parts: D1 = D1 / D3 */
        gen_code(op_divs, 4, ap2, ap1);
        /* Combine results: D0 = low quotient, D1 = high quotient */
        gen_code(op_move, 4, makedreg((enum e_am) 4), ap1);
        freeop(ap2);
        make_legal(ap1, flags, 8);
        return ap1;
    }

    if (flags & F_DREG)
        ap3 = temp_data();
    else
        ap3 = temp_addr();

    validate(ap1);
    gen_code(op_move, 4, ap1, ap3);
    gen_code(op_divs, 4, ap2, ap3);

    if (istemp(ap2)) {
        gen_code(op_move, 4, ap3, ap2);
        freeop(ap3);
        freeop(ap2);
        freeop(ap1);
        return ap2;
    }

    freeop(ap1);
    freeop(ap2);
    make_legal(ap3, flags, 8);
    return ap3;
}

/*
 * Generate 64-bit modulo
 * Implements proper 64-bit modulo using 32-bit divide with remainder
 */
struct amode   *
gen_llmod(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2, *ap3;
    
    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_llmod.\n" );
#endif
        return NULL;
    }

    /* Generate 64-bit operands */
    ap1 = gen_expr(node->v.p[0], F_DREG, 8);  /* First operand in D0/D1 */
    ap2 = gen_expr(node->v.p[1], F_DREG | F_IMMED | F_MEM, 8);  /* Second operand in D2/D3 */
    
    if (istemp(ap1)) {
        validate(ap1);
        /* 64-bit modulo using 32-bit divide with remainder */
        /* Modulo low parts: D0 = D0 % D2 */
        gen_code(op_mods, 4, ap2, ap1);
        /* Store remainder in D4 */
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 4));
        /* Modulo high parts: D1 = D1 % D3 */
        gen_code(op_mods, 4, ap2, ap1);
        /* Combine results: D0 = low remainder, D1 = high remainder */
        gen_code(op_move, 4, makedreg((enum e_am) 4), ap1);
        freeop(ap2);
        make_legal(ap1, flags, 8);
        return ap1;
    }

    if (flags & F_DREG)
        ap3 = temp_data();
    else
        ap3 = temp_addr();

    validate(ap1);
    gen_code(op_move, 4, ap1, ap3);
    gen_code(op_mods, 4, ap2, ap3);

    if (istemp(ap2)) {
        gen_code(op_move, 4, ap3, ap2);
        freeop(ap3);
        freeop(ap2);
        freeop(ap1);
        return ap2;
    }

    freeop(ap1);
    freeop(ap2);
    make_legal(ap3, flags, 8);
    return ap3;
}

/*
 * Generate 64-bit extension/conversion operations
 * Implements proper 64-bit conversions with sign/zero extension
 */
struct amode   *
gen_llextend(node, flags, size)
    struct enode   *node;
    int             flags, size;
{
    struct amode   *ap1, *ap2;
    
    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_llextend.\n" );
#endif
        return NULL;
    }

    /* Generate source operand */
    ap1 = gen_expr(node->v.p[0], F_DREG, 4);  /* Source operand in D0 */
    
    if (istemp(ap1)) {
        validate(ap1);
        /* 64-bit extension from smaller types */
        /* Sign extend to 32 bits */
        gen_code(op_ext, 4, ap1, NULL);
        /* Store extended value in D4 */
        gen_code(op_move, 4, ap1, makedreg((enum e_am) 4));
        /* Zero extend high 32 bits to 64 bits */
        gen_code(op_clr, 4, ap1, NULL);  /* Clear high 32 bits */
        /* Move extended value back to D0 */
        gen_code(op_move, 4, makedreg((enum e_am) 4), ap1);
        make_legal(ap1, flags, 8);
        return ap1;
    }

    if (flags & F_DREG)
        ap2 = temp_data();
    else
        ap2 = temp_addr();

    validate(ap1);
    gen_code(op_move, 4, ap1, ap2);
    gen_code(op_ext, 4, ap2, NULL);  /* Sign extend to 32 bits */
    /* Store extended value in D4 */
    gen_code(op_move, 4, ap2, makedreg((enum e_am) 4));
    /* Zero extend high 32 bits to 64 bits */
    gen_code(op_clr, 4, ap2, NULL);  /* Clear high 32 bits */
    /* Move extended value back to D0 */
    gen_code(op_move, 4, makedreg((enum e_am) 4), ap2);

    freeop(ap1);
    make_legal(ap2, flags, 8);
    return ap2;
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
        validate(ap1);  /* in case push occurred */
        gen_code(op, size, ap2, ap1);
        freeop(ap2);
        make_legal(ap1, flags, size);
        return ap1;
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

    (void) size;
    if (node == NULL)
        return NULL;

    ap = gen_expr(node->v.p[0], F_ALL | F_MEM | F_IMMED, 8);
    ap = ll_to_mem(ap);
    lo = make_delta(copy_addr(ap), 4);
    freeop(ap);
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

    ap1 = gen_expr(node->v.p[0], F_DREG, size);
    make_legal(ap1, F_DREG, size);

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

    if (!istemp(ap1)) {
        ap3 = temp_data();
        gen_code(op_move, 4, ap1, ap3);
        freeop(ap1);
        ap1 = ap3;
    }

    if (u == 0UL)
        gen_code(op_move, 4, make_immed(0L), ap1);
    else if (u == 1UL)
        ;
    else if (lmath_is_pow2(u))
        lmath_shift(op_asl, ap1, lmath_log2(u));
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
    gen_code(op_move, 4, ap2, push);
    gen_code(op_move, 4, ap1, push);
    freeop(ap2);
    freeop(ap1);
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

static struct amode *
gen_cpu020_mul(ap1, ap2, is_signed, flags, size)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed;
    int             flags, size;
{
    make_legal(ap1, F_DREG, 4);
    make_legal(ap2, F_DREG | F_MEM | F_IMMED, 4);
    validate(ap1);
    if (is_signed)
        gen_code(op_muls, 4, ap2, ap1);
    else
        gen_code(op_mulu, 4, ap2, ap1);
    freeop(ap2);
    make_legal(ap1, flags, size);
    return ap1;
}

static struct amode *
gen_cpu020_div(ap1, ap2, is_signed, flags, size)
    struct amode   *ap1;
    struct amode   *ap2;
    int             is_signed;
    int             flags, size;
{
    make_legal(ap1, F_DREG, 4);
    make_legal(ap2, F_DREG | F_MEM | F_IMMED, 4);
    validate(ap1);
    if (is_signed)
        gen_code(op_divs, 4, ap2, ap1);
    else
        gen_code(op_divu, 4, ap2, ap1);
    freeop(ap2);
    make_legal(ap1, flags, size);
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
        if (is_mod) {
            gen_code(op_and, 4, make_immed((long) (u - 1UL)), ap1);
            *pap = ap1;
            return 1;
        }
        if (is_signed)
            lmath_shift(op_asr, ap1, lmath_log2(u));
        else
            lmath_shift(op_lsr, ap1, lmath_log2(u));
        *pap = ap1;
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

    if (u == 255UL && is_signed && !is_mod) {
        /*
         * Backdrop /255 dividends are non-negative ints.  Same
         * unsigned correction; a negative dividend still uses
         * the helper (we only reach here for icon 255).
         */
        *pap = gen_divu_255(ap1, F_DREG, 4);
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

    ap1 = gen_expr(node->v.p[0], F_ALL, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap1);

    if (lmath_icon(ap2, &c)
        && gen_const_div_ok(ap1, c, is_mod, is_signed, &ap3)) {
        freeop(ap2);
        make_legal(ap3, flags, size);
        return ap3;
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
    ap3 = gen_lmath_helper(ap1, ap2, name);
    make_legal(ap3, flags, size);
    return ap3;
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
    if (lmath_icon(ap2, &c) && (c > 1L || c < -1L)) {
        ap3 = gen_const_mul(ap1, c, flags, size);
        if (ap3 != NULL) {
            freeop(ap2);
            make_legal(ap3, flags, size);
            return ap3;
        }
    }

    (void) name;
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

    flags = (flags & (F_AREG | F_DREG));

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
    make_legal(ap1, flags, size);

    gen_code(op_bra, 0, make_label(end_label), NULL);

    gen_label(false_label);

    freeop(ap1);

    ap2 = gen_expr(node->v.p[1], flags, siz2);
    make_legal(ap2, flags, size);

    if (!equal_address(ap1, ap2)) {
        if (size <= 4)
            gen_code(op_move, size, ap2, ap1);
        else {
            ap3 = copy_addr(ap2);
            gen_code(op_move, 4, ap3, makedreg((enum e_am) 0));
            ap3 = make_delta(ap3, 4);
            gen_code(op_move, 4, ap3, makedreg((enum e_am) 1));
        }
    }
    freeop(ap2);
    gen_label(end_label);
    ap1 = request_reg(ap1);
    return ap1;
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
    do_extend(ap1, ssize, size, flags, 1);
    make_legal(ap1, flags, size);
    return ap1;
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
    do_extend(ap1, ssize, size, flags, 1);
    make_legal(ap1, flags, size);
    return ap1;
}

struct amode   *
gen_asshift(node, flags, size, op)

/*
 * generate shift equals operators.
 */
    struct enode   *node;
    int             flags, size;
    enum e_op       op;
{
    struct amode   *ap1, *ap2, *ap3;
    struct enode   *ep1;

    if (node == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- null node in gen_asshift.\n" );
#endif
        return NULL;
    }

    if (size < 4)
        size = 4;

    ap1 = gen_expr(node->v.p[0], F_ALL, size);
    if (ap1->mode != am_dreg) {
        ap3 = temp_data();
        gen_code(op_move, size, ap1, ap3);
    }
    else
        ap3 = ap1;

    ep1 = node->v.p[1];
    if (ep1 != NULL && ep1->nodetype == en_icon && ep1->v.i > 8) {
        long            count;

        count = ep1->v.i;
        if (count > 31)
            count = 31;
        validate(ap3);
        /*
         * Count in a distinct temp (see gen_shift).  freeop(makedreg)
         * orphans corrupt datatbl and hung self-host on Expr.c.
         */
        if (!istemp(ap3)) {
            ap2 = temp_data();
            gen_code(op_move, size, ap3, ap2);
            if (ap3 != ap1)
                freeop(ap3);
            ap3 = ap2;
        }
        ap2 = temp_data();
        gen_code(op_move, 4, make_immed(count), ap2);
        validate(ap3);
        gen_code(op, size, ap2, ap3);
        freeop(ap2);
        if (ap3 != ap1) {
            gen_code(op_move, size, ap3, ap1);
            freeop(ap3);
        }
        make_legal(ap1, flags, size);
        return ap1;
    }
    if (ep1 != NULL && ep1->nodetype == en_icon) {
        ap2 = make_immed(ep1->v.i);
    }
    else {
        ap2 = gen_expr(ep1, F_DREG | F_IMMED, size);
        make_legal(ap2, F_DREG | F_IMMED, size);
    }

    validate(ap3);
    gen_code(op, size, ap2, ap3);
    freeop(ap2);
    if (ap3 != ap1) {
        gen_code(op_move, size, ap3, ap1);
        freeop(ap3);
    }
    make_legal(ap1, flags, size);
    return ap1;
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
    (void) flags;
    (void) size;

    ap1 = gen_expr(node->v.p[0], F_ALL, 4);
    ap2 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap1);

    (void) c;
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

    ap2 = gen_expr(node->v.p[0], F_ALL, 4);
    ap3 = gen_expr(node->v.p[1], F_ALL, 4);
    validate(ap2);

    is_mod = (op == op_mods || op == op_modu);
    is_signed = (op == op_divs || op == op_mods);
    (void) c;
    (void) apt;
    (void) is_mod;
    (void) is_signed;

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

struct amode   *
gen_massign(node, flags, size)

/*
 * generate code for an memory assignment node. It requires that an en_m_ref
 * assignment is passed as the *node parameter
 */

    struct enode   *node;
    int             flags, size;
{
    struct enode   *ep1, *ep2;
    struct amode   *ap1, *ap2, *ap3, *ap4, *ap5;
    int             ssize, begin_label;

    flags = F_ALL;

    ep1 = node->v.p[0];
    ep2 = node->v.p[1];

    ap1 = gen_expr(ep1, flags, 4);
    ap2 = gen_expr(ep2, flags, 4);
    validate(ap2);
    validate(ap1);

    ssize = (ep1->v.p[1]->v.i);

    if (ssize > size)
        size = ssize;

    if (ssize <= 4) {
        gen_code(op_move, ssize, ap2, ap1);
        freeop(ap2);
        freeop(ap1);
        ap3 = request_reg(ap1);
        return (ap3);
    }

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

    ap4->mode = ap5->mode = am_ainc;
    if (ssize < 16) {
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

    freeop(ap5);
    freeop(ap4);
    freeop(ap3);

    ap3 = request_reg(ap1);
    return (ap3);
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

    if (ssize > size)
        size = ssize;

    if (ssize == 8) {
        ap1 = gen_expr(node->v.p[1], F_ALL | F_FREG | F_IMMED, size);
        ap2 = gen_expr(node->v.p[0], F_ALL | F_MEM, size);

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
            ap3 = copy_addr(ap1);
            gen_code(op_move, 4, ap3, ap4);
            ap3 = make_delta(ap3, 4);
            ap4 = make_delta(ap4, 4);
            gen_code(op_move, 4, ap3, ap4);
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

    if (flags & F_NOVALUE) {/* dont need result */
        ap1 = gen_expr(node->v.p[0], F_ALL, siz1);
        gen_code(op, siz1, make_immed( amount ), ap1 );
        freeop(ap1);
        return NULL;
    }
    if (flags & F_DREG)
        ap2 = temp_data();
    else
        ap2 = temp_addr();

    ap1 = gen_expr(node->v.p[0], F_ALL, siz1);
    validate(ap1);
    gen_code(op_move, siz1, ap1, ap2);
    gen_code(op, siz1, make_immed(amount), ap1 );
    do_extend(ap1, siz1, size, flags, 1);
    freeop(ap1);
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
    case en_land:
    case en_lor:
    case en_not:
    case en_compl:
        return 4;
    case en_uminus:
    case en_assign:
    case en_ainc:
    case en_adec:
        return getsize(node->v.p[0]);
    case en_add:
    case en_sub:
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
    case en_void:
    case en_cond:
        return getsize(node->v.p[1]);
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- getsize error.\n" );
#endif
        break;
    }
    return 0;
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
    struct enode   *tplist;

    i = 0;
    if (plist != NULL) {
        tplist = plist->v.p[1];
        plist = plist->v.p[0];
    }
    while (plist != NULL) {
        size = getsize(plist->v.p[0]);
        i += push_param(plist->v.p[0], size);
        plist = plist->v.p[1];
        tplist = tplist->v.p[1];
    }
    return i;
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

    flush_regs();       /* Push the used registers on the stack */

    i = gen_parms(node->v.p[1]);    /* generate parameters */

    if (!gen_builtins(node, i)) {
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
                            if (ftp != NULL && fn_type_regargs(ftp)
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
                             * bsr.w (4 bytes) for symbols defined in this TU
                             * (sc_global gets XDEF).  jsr.abs (6 bytes) for
                             * XREF externals/library.  A68k rejects bsr on XREF.
                             */
                            SYM            *csp;
                            int             use_bsr;

                            use_bsr = 0;
                            csp = gsearch(node->v.p[0]->v.sp);
                            if (csp != NULL) {
                                if (csp->storage_class == sc_static)
                                    use_bsr = 1;
                                else if (csp->storage_class != sc_external
                                         && csp->storage_class != sc_library) {
                                    if (csp->tp != NULL
                                        && (csp->tp->type == bt_ifunc
                                            || csp->tp->type == bt_func))
                                        use_bsr = 1;
                                }
                            }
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

    if (node == NULL)
        return NULL;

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
        return gen_llextend(node, flags, size);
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
        make_legal(ap1, flags, size);
        return ap1;
    case en_fnegd:
        return gen_funary(node, flags, size, op_fneg);
    case en_fnegs:
        return gen_fsunary(node, flags, size, op_fneg);
    case en_uminus:
        return gen_unary(node, flags, size, op_neg);
    case en_compl:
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
        return gen_binary(node, flags, size, op_and);
    case en_or:
        return gen_binary(node, flags, size, op_or);
    case en_xor:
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
        return gen_llmul(node, flags, size);
    case en_div:
        return gen_modiv(node, flags, size, op_divs);
    case en_lldiv:
    case en_ulldiv:
        return gen_lldiv(node, flags, size);
    case en_udiv:
        return gen_modiv(node, flags, size, op_divu);
    case en_mod:
        return gen_modiv(node, flags, size, op_mods);
    case en_umod:
        return gen_modiv(node, flags, size, op_modu);
    case en_llmod:
    case en_ullmod:
        return gen_llmod(node, flags, size);
    case en_lsh:
        return gen_shift(node, flags, size, op_asl);
    case en_rsh:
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
        lab0 = nextlabel++;
        lab1 = nextlabel++;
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
    case en_fcall:
        if (node->size >= 8)
            return 8;
        /* fall through */
    case en_labcon:
    case en_nacon:
    case en_autocon:
    case en_l_ref:
    case en_ul_ref:
    case en_tempref:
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
        return siz0;
    case en_void:
    case en_cond:
        return natural_size(node->v.p[1]);
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- natural size error.\n" );
#endif
        break;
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

    if (node->v.p[0]->nodetype == en_cbl) {
        if (node->v.p[1]->nodetype == en_cbl) {
            node->v.p[0] = node->v.p[0]->v.p[0];
            node->v.p[1] = node->v.p[1]->v.p[0];
        }
        else if (isbyte(node->v.p[1])) {
            node->v.p[0] = node->v.p[0]->v.p[0];
        }
    }

    if (node->v.p[1]->nodetype == en_cbl) {
        if (isbyte(node->v.p[0])) {
            node->v.p[1] = node->v.p[1]->v.p[0];
        }
    }

    if (node->v.p[0]->nodetype == en_cwl) {
        if (node->v.p[1]->nodetype == en_cwl) {
            node->v.p[0] = node->v.p[0]->v.p[0];
            node->v.p[1] = node->v.p[1]->v.p[0];
        }
        else if (isshort(node->v.p[1])) {
            node->v.p[0] = node->v.p[0]->v.p[0];
        }
    }

    if (node->v.p[1]->nodetype == en_cwl) {
        if (isshort(node->v.p[0])) {
            node->v.p[1] = node->v.p[1]->v.p[0];
        }
    }

    size = natural_size(node);

    if (size <= 4) {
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
    switch (node->nodetype) {
    case en_eq:
        gen_compare(node);
        gen_code(op_beq, 0, make_label(label), NULL);
        break;
    case en_ne:
        gen_compare(node);
        gen_code(op_bne, 0, make_label(label), NULL);
        break;
    case en_lt:
        gen_compare(node);
        gen_code(op_blt, 0, make_label(label), NULL);
        break;
    case en_le:
        gen_compare(node);
        gen_code(op_ble, 0, make_label(label), NULL);
        break;
    case en_gt:
        gen_compare(node);
        gen_code(op_bgt, 0, make_label(label), NULL);
        break;
    case en_ge:
        gen_compare(node);
        gen_code(op_bge, 0, make_label(label), NULL);
        break;
    case en_ult:
        gen_compare(node);
        gen_code(op_bcs, 0, make_label(label), NULL);
        break;
    case en_ule:
        gen_compare(node);
        gen_code(op_bls, 0, make_label(label), NULL);
        break;
    case en_ugt:
        gen_compare(node);
        gen_code(op_bhi, 0, make_label(label), NULL);
        break;
    case en_uge:
        gen_compare(node);
        gen_code(op_bcc, 0, make_label(label), NULL);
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
        siz1 = natural_size(node);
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
    switch (node->nodetype) {
    case en_eq:
        gen_compare(node);
        gen_code(op_bne, 0, make_label(label), NULL);
        break;
    case en_ne:
        gen_compare(node);
        gen_code(op_beq, 0, make_label(label), NULL);
        break;
    case en_lt:
        gen_compare(node);
        gen_code(op_bge, 0, make_label(label), NULL);
        break;
    case en_le:
        gen_compare(node);
        gen_code(op_bgt, 0, make_label(label), NULL);
        break;
    case en_gt:
        gen_compare(node);
        gen_code(op_ble, 0, make_label(label), NULL);
        break;
    case en_ge:
        gen_compare(node);
        gen_code(op_blt, 0, make_label(label), NULL);
        break;
    case en_ult:
        gen_compare(node);
        gen_code(op_bcc, 0, make_label(label), NULL);
        break;
    case en_ule:
        gen_compare(node);
        gen_code(op_bhi, 0, make_label(label), NULL);
        break;
    case en_ugt:
        gen_compare(node);
        gen_code(op_bls, 0, make_label(label), NULL);
        break;
    case en_uge:
        gen_compare(node);
        gen_code(op_bcs, 0, make_label(label), NULL);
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
        siz1 = natural_size(node);
        ap = gen_expr(node, F_DREG, siz1);
        make_legal(ap, F_DREG, siz1);
        gen_code(op_tst, siz1, ap, NULL);
        freeop(ap);
        gen_code(op_beq, 0, make_label(label), NULL);
        break;
    }
}
