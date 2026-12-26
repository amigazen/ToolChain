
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
 * $Log:	PeepGen.c,v $
 * Revision 3.33  90/04/05  22:43:45  lionel
 * Added code to rip out superfluous sign extensions after a moveq subst.
 * 
 * Revision 3.32  90/02/03  16:25:14  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * PeepGen.c
 * 
 * Improves code generation using peephole optimization.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

void   opt3();
void   opt_omit_frame();
static long     peep_target();
static int      peep_is_bcc();
static int      peep_imm32();
static long     of_push_bytes();
void   peep_move();
static void legal_autocon();
extern char    *xalloc();
extern struct amode *make_delta();
extern struct enode *makenode();
extern struct amode *makeareg();
extern struct amode *makedreg();
static int      peep_flags_dead();
static void     peep_delete();
static struct ocode *peep_next();
static struct ocode *peep_prev();
static int      peep_is_bcc();
static int      peep_imm32();
static long     of_push_bytes();
extern struct amode *make_immed();
extern struct amode *make_indx();
extern int      total_errors;
static void     peep_vt();
extern int      func_final_flush;
extern void     flow_opt();
extern int      flow_same(), flow_keep();
static void     peep_small_folds();
static void     peep_leaf_rename();
static void     peep_xjump();
static void     peep_bcc_over();
static void     peep_bra_next();
static void     peep_ext_narrow();
static void     peep_dup_and();
static int      vt_known();
static int      peep_dwrites();
static int      peep_amode_has_dreg();
static int      vt_node_eq();
extern struct amode *make_label();
static int      peep_mentions_d();
static int      peep_dreg_dead();
extern struct amode *make_mask();

struct ocode   *peep_head = NULL, *peep_tail = NULL;

struct amode   *
copy_addr(ap)

/*
 * copy an address mode structure (these things dont last).
 */
    struct amode   *ap;
{
    struct amode   *newap;

    if (ap == NULL)
        return NULL;
    newap = (struct amode *) xalloc(sizeof(struct amode));
    newap->mode = ap->mode;
    newap->preg = ap->preg;
    newap->sreg = ap->sreg;
    newap->scale = ap->scale;
    newap->tempflag = ap->tempflag;
    newap->deep = ap->deep;
    newap->offset = ap->offset;
    return newap;
}

void
add_peep(new)

/*
 * add the ocoderuction pointed to by new to the peep list.
 */
    struct ocode   *new;
{
    if (peep_head == NULL) {
        peep_head = peep_tail = new;
        new->fwd = NULL;
        new->back = NULL;
    }
    else {
        new->fwd = NULL;
        new->back = peep_tail;
        peep_tail->fwd = new;
        peep_tail = new;
    }
}

void
gen_code(op, len, ap1, ap2)

/*
 * generate a code sequence into the peep list.
 */
    enum e_op       op;
    int             len;
    struct amode   *ap1, *ap2;
{
    struct ocode   *new;
    struct amode   *s2, *d2;

    /*
     * A68k has no .f size (PDC-ism).  Any 64-bit move must be two .l
     * transfers - same model SAS/C uses.  An/Dn cannot hold 8 bytes;
     * make_legal must not request that, but split here as a backstop.
     */
    if (op == op_move && len == 8 && ap1 != NULL && ap2 != NULL) {
        if (ap2->mode == am_areg
            && ap1->mode != am_areg && ap1->mode != am_dreg
            && ap1->mode != am_immed && ap1->mode != am_freg) {
            /* Memory EA -> An: address of the 64-bit object. */
            gen_code(op_lea, 0, ap1, ap2);
            return;
        }
        if (ap2->mode == am_dreg || ap1->mode == am_areg
            || ap1->mode == am_dreg) {
            gen_code(op_move, 4, ap1, ap2);
            return;
        }
        gen_code(op_move, 4, ap1, ap2);
        s2 = make_delta(copy_addr(ap1), 4);
        d2 = make_delta(copy_addr(ap2), 4);
        if (s2 != NULL && d2 != NULL)
            gen_code(op_move, 4, s2, d2);
        return;
    }

    new = (struct ocode *) xalloc(sizeof(struct ocode));
    new->opcode = op;
    new->length = len;
    new->oper1 = copy_addr(ap1);
    new->oper2 = copy_addr(ap2);
    add_peep(new);
}

void
gen_label(labno)

/*
 * add a compiler generated label to the peep list.
 */
    int             labno;
{
    struct ocode   *new;

    new = (struct ocode *) xalloc(sizeof(struct ocode));
    new->opcode = op_label;
    new->oper1 = (struct amode *) labno;
    add_peep(new);
}

void
put_ocode(p)

/*
 * output the instruction passed.
 */
    struct ocode   *p;
{
    put_code(p->opcode, p->length, p->oper1, p->oper2);
}

/*
 * Without -O, opt3 does not run, but the address of a local still reaches
 * here as move.l #n(Fp),<ea> (gen_expr en_autocon is a pseudo-immediate),
 * which is not an instruction.  Make it lea / pea, or for a data register
 * move.l Fp,Dn / add.l #n,Dn.  (-n compiles of &local failed to assemble.)
 */
static void
legal_autocon()
{
    struct ocode   *ip;
    struct ocode   *np;
    long            off;

    for (ip = peep_head; ip != NULL; ip = ip->fwd) {
        if (ip->opcode != op_move || ip->oper1 == NULL || ip->oper2 == NULL
            || ip->oper1->mode != am_immed || ip->oper1->offset == NULL
            || ip->oper1->offset->nodetype != en_autocon)
            continue;
        if (ip->oper2->mode == am_areg
            || (ip->oper2->mode == am_adec && (int) ip->oper2->preg == 7)) {
            peep_move(ip);
            continue;
        }
        if (ip->oper2->mode == am_dreg && ip->length == 4) {
            off = frame_disp(icon_unpoison(ip->oper1->offset->v.i));
            ip->oper1 = makeareg((enum e_am) frame_areg());
            np = (struct ocode *) xalloc(sizeof(struct ocode));
            np->opcode = op_add;
            np->length = 4;
            np->oper1 = make_immed(off);
            np->oper2 = copy_addr(ip->oper2);
            np->fwd = ip->fwd;
            np->back = ip;
            if (ip->fwd != NULL)
                ip->fwd->back = np;
            else
                peep_tail = np;
            ip->fwd = np;
            ip = np;
        }
    }
}

/* most bytes an extension for ap can take (68020 full formats) */
static long
peep_ext_max(ap, len)
    struct amode   *ap;
    int             len;
{
    if (ap == NULL)
        return 0;
    switch (ap->mode) {
    case am_dreg: case am_areg: case am_ind: case am_ainc: case am_adec:
    case am_freg: case am_pair: case am_fpreg:
        return 0;
    case am_mask:
        return 2;
    case am_immed:
        return len > 4 ? (long) len : 4L;
    default:
        return 10;      /* d32 index with outer displacement */
    }
}

/*
 * Word jump tables (gendirswitch) hold Lcase-Ltab, read with a
 * sign-extending jmp tab(PC,D0.w): case code past 32K would wrap.  If
 * the function could be that large, go back to DC.l entries:
 *     add.l D0,D0 / move.l tab(PC,D0.l),A0 / jmp (A0)
 */
/* most bytes the code in the peep list can assemble to */
static long
peep_size_bound()
{
    struct ocode   *p;
    long            n;

    n = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode))
            continue;
        if (p->opcode == op_asm)
            return 0x7FFFFFFFL;
        if (p->opcode == op_dc) {
            n += 2L * (p->length > 4 ? p->length : 4);
            continue;
        }
        n += 6 + peep_ext_max(p->oper1, p->length)
            + peep_ext_max(p->oper2, p->length);
    }
    return n;
}

static void
fix_word_tables()
{
    struct ocode   *p, *np;

    if (peep_size_bound() < 30000L)
        return;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_move && p->length == 2 && p->oper1 != NULL
            && p->oper1->mode == am_indx2 && (int) p->oper1->preg == 8) {
            /* the add.l D0,D0 before it: scale by 4 */
            np = (struct ocode *) xalloc(sizeof(struct ocode));
            *np = *p->back;
            np->back = p->back;
            np->fwd = p;
            p->back->fwd = np;
            p->back = np;
            p->length = 4;
            p->oper2 = makeareg((enum e_am) 0);
        }
        else if (p->opcode == op_jmp && p->oper1 != NULL
                 && p->oper1->mode == am_indx2
                 && (int) p->oper1->preg == 9) {
            p->oper1 = makeareg((enum e_am) 0);
            p->oper1->mode = am_ind;
        }
        else if (p->opcode == op_dc && p->length == 2 && p->oper1 != NULL
                 && p->oper1->offset != NULL
                 && p->oper1->offset->nodetype == en_sub
                 && p->oper1->offset->v.p[0] != NULL
                 && p->oper1->offset->v.p[0]->nodetype == en_labcon) {
            p->length = 4;
            p->oper1 = copy_addr(p->oper1);
            p->oper1->offset = p->oper1->offset->v.p[0];
        }
    }
}

/*
 * movem.l of one register is move.l: 2 bytes and 4 cycles less.  move.l
 * sets the flags (movem does not) except a pop into An, so the others
 * need dead flags after them.
 */
static void
peep_movem1()
{
    struct ocode   *p;
    struct amode  **mp;
    long            m;
    int             r;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode != op_movem || p->oper1 == NULL || p->oper2 == NULL)
            continue;
        mp = p->oper1->mode == am_mask ? &p->oper1
            : p->oper2->mode == am_mask ? &p->oper2 : NULL;
        if (mp == NULL)
            continue;
        m = (long) (*mp)->offset;
        if (m <= 0 || m > 0xFFFFL || (m & (m - 1)) != 0)
            continue;
        for (r = 0; (1L << r) != m; r++)
            ;
        if (!(mp == &p->oper2 && r >= 8) && !peep_flags_dead(p))
            continue;
        *mp = r >= 8 ? makeareg((enum e_am) (r - 8))
            : makedreg((enum e_am) r);
        p->opcode = op_move;
        p->length = 4;
    }
}

extern struct slit *pool_entry();
extern long     pool_bytes();
extern void     dump_owned_lits();

int             func_final_flush = 0;   /* Func.c: end of a function */

/* mark the pool entries an operand uses as owned; their bytes */
static long
pool_mark(ep)
    struct enode   *ep;
{
    struct slit    *lp;

    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_labcon:
        lp = pool_entry((long) ep->v.i);
        if (lp == NULL || lp->owned)
            return 0;
        lp->owned = 1;
        return pool_bytes(lp);
    case en_add: case en_sub:
        return pool_mark(ep->v.p[0]) + pool_mark(ep->v.p[1]);
    case en_uminus:
        return pool_mark(ep->v.p[0]);
    default:
        return 0;
    }
}

/* only these modes keep an expression tree in offset (am_mask: bits) */
static long
pool_mark_ap(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return 0;
    switch (ap->mode) {
    case am_direct: case am_immed: case am_indx: case am_indx2:
    case am_indx3:
        return pool_mark(ap->offset);
    default:
        return 0;
    }
}

/* Ln or Ln+k for an owned pool entry: can be Ln(PC) */
static int
pool_operand(ap)
    struct amode   *ap;
{
    struct enode   *ep;
    struct slit    *lp;

    if (ap == NULL || ap->mode != am_direct || ap->offset == NULL)
        return 0;
    ep = ap->offset;
    if (ep->nodetype == en_add && ep->v.p[1] != NULL
        && ep->v.p[1]->nodetype == en_icon)
        ep = ep->v.p[0];
    if (ep == NULL || ep->nodetype != en_labcon)
        return 0;
    lp = pool_entry((long) ep->v.i);
    return lp != NULL && lp->owned;
}

static int
peep_is_reg(ap)
    struct amode   *ap;
{
    return ap != NULL && (ap->mode == am_dreg || ap->mode == am_areg);
}

static void
pool_to_pc(pap)
    struct amode  **pap;
{
    struct amode   *ap;

    ap = copy_addr(*pap);
    ap->mode = am_indx;
    ap->preg = (enum e_am) 8;
    *pap = ap;
}

/*
 * The function's literals go right after it (dump_owned_lits); source
 * operands naming them become Ln(PC): 2 bytes and a relocation less
 * than abs.l, when function and pool are surely within 32K.
 */
static void
pool_pcrel()
{
    struct ocode   *p;
    long            bytes;

    bytes = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode))
            continue;
        bytes += pool_mark_ap(p->oper1) + pool_mark_ap(p->oper2);
    }
    if (bytes == 0 || peep_size_bound() + bytes >= 30000L)
        return;
    for (p = peep_head; p != NULL; p = p->fwd) {
        switch (p->opcode) {
        case op_lea: case op_pea:
            if (pool_operand(p->oper1))
                pool_to_pc(&p->oper1);
            break;
        case op_move: case op_movea:
            if (pool_operand(p->oper1) && !pool_operand(p->oper2))
                pool_to_pc(&p->oper1);
            break;
        case op_movem:
            if (pool_operand(p->oper1) && p->oper2 != NULL
                && p->oper2->mode == am_mask)
                pool_to_pc(&p->oper1);
            break;
        case op_add: case op_sub: case op_and: case op_or:
        case op_adda: case op_suba: case op_cmpa:
        case op_muls: case op_mulu: case op_divs: case op_divu:
            if (pool_operand(p->oper1) && peep_is_reg(p->oper2))
                pool_to_pc(&p->oper1);
            break;
        case op_cmp:            /* printed oper2,oper1 */
            if (pool_operand(p->oper2) && peep_is_reg(p->oper1))
                pool_to_pc(&p->oper2);
            break;
        default:
            break;
        }
    }
}

/* k > 0 if ip is addq/add/adda #k,A7 or lea k(A7),A7 */
static long
peep_sp_pop(ip)
    struct ocode   *ip;
{
    unsigned long   u;

    if (ip == NULL || ip->oper2 == NULL || ip->oper2->mode != am_areg
        || (int) ip->oper2->preg != 7)
        return 0;
    if ((ip->opcode == op_addq || ip->opcode == op_add
         || ip->opcode == op_adda) && peep_imm32(ip->oper1, &u)
        && u > 0 && u < 0x8000UL)
        return (long) u;
    if (ip->opcode == op_lea && ip->oper1 != NULL
        && ip->oper1->mode == am_indx && (int) ip->oper1->preg == 7
        && ip->oper1->offset != NULL
        && ip->oper1->offset->nodetype == en_icon
        && ip->oper1->offset->v.i > 0 && ip->oper1->offset->v.i < 0x8000L)
        return (long) ip->oper1->offset->v.i;
    return 0;
}

/* a call's argument cleanup: a pop right after jsr/bsr */
static long
peep_call_pop(ip)
    struct ocode   *ip;
{
    struct ocode   *pv;

    pv = peep_prev(ip);
    if (pv == NULL || (pv->opcode != op_jsr && pv->opcode != op_bsr))
        return 0;
    return peep_sp_pop(ip);
}

/*
 * An A7 operand while k bytes of arguments stay on the stack: n(A7)
 * moves to n+k (in *fix, applied when the merge is sure).  0 if it
 * cannot be followed.
 */
static int
peep_sp_ok(ap)
    struct amode   *ap;
{
    if (ap == NULL || (int) ap->preg != 7)
        return 1;
    switch (ap->mode) {
    case am_adec:
        return 1;           /* a push: relative to the SP of the moment */
    case am_indx: case am_indx2:
        return ap->offset != NULL && ap->offset->nodetype == en_icon;
    case am_dreg: case am_immed: case am_direct: case am_mask:
    case am_freg: case am_pair: case am_fpreg:
        return 1;           /* D7, not A7 */
    default:
        return 0;           /* A7 itself, (A7), (A7)+ */
    }
}

static void
peep_sp_shift(pap, k)
    struct amode  **pap;
    long            k;
{
    struct amode   *ap;

    ap = *pap;
    if (ap == NULL || (int) ap->preg != 7
        || (ap->mode != am_indx && ap->mode != am_indx2))
        return;
    ap = copy_addr(ap);
    ap->offset = makenode(en_icon, (*pap)->offset->v.i + k, NULL);
    *pap = ap;
}

/*
 * Deferred argument pops: bsr f / addq.w #4,A7 / ... / bsr g / addq.w #8,A7
 * becomes bsr f / ... / bsr g / add.w #12,A7 within straight-line code,
 * A7-relative operands in between moved by the bytes left pushed.
 */
static void
peep_defer_pop()
{
    struct ocode   *p, *q, *nx, *r;
    long            k, m, t, pushed;
    int             n, ok;

    for (p = peep_head; p != NULL; p = nx) {
        nx = p->fwd;
        if ((k = peep_call_pop(p)) == 0)
            continue;
        /*
         * Only the next call's arguments may be pushed in between: a
         * temporary pushed and popped round the call would sit on top
         * of the bytes left behind.
         */
        ok = 0;
        pushed = 0;
        for (q = peep_next(p), n = 0; q != NULL && n < 40;
             q = peep_next(q), n++) {
            if ((m = peep_call_pop(q)) != 0) {
                ok = m == pushed;
                break;
            }
            switch (q->opcode) {
            case op_label: case op_bra: case op_jmp: case op_rts:
            case op_rte: case op_rtr: case op_asm: case op_dc:
            case op_link: case op_unlk: case op_movem:
            case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf:
            case op_dbge: case op_dbgt: case op_dbhi: case op_dble:
            case op_dbls: case op_dbmi: case op_dbne: case op_dbpl:
            case op_dbra: case op_dbt: case op_dbvc: case op_dbvs:
                n = 99;
                break;
            default:
                if (peep_is_bcc(q->opcode) || !peep_sp_ok(q->oper1)
                    || !peep_sp_ok(q->oper2))
                    n = 99;
                break;
            }
            if (n >= 99)
                break;
            if (q->opcode == op_pea)
                pushed += 4;
            else if (q->oper2 != NULL && q->oper2->mode == am_adec
                     && (int) q->oper2->preg == 7)
                pushed += of_push_bytes(q->length);
            else if (q->oper2 == NULL && q->oper1 != NULL
                     && q->oper1->mode == am_adec
                     && (int) q->oper1->preg == 7)
                pushed += of_push_bytes(q->length);
        }
        if (!ok || (t = k + m) >= 0x8000L)
            continue;
        for (r = peep_next(p); r != q; r = peep_next(r)) {
            peep_sp_shift(&r->oper1, k);
            peep_sp_shift(&r->oper2, k);
        }
        q->opcode = t <= 8 ? op_addq : op_add;
        q->length = 2;
        q->oper1 = make_immed(t);
        q->oper2 = makeareg((enum e_am) 7);
        peep_delete(p);
    }
}

/*
 * Code no path reaches (statements after a return, a loop only entered by
 * one): removed.  The passes that follow registers and the stack depth
 * start from reachable labels, so it was left half translated.
 */
static char    *ur_lab;
static long     ur_nlab;
static int      ur_new;

static void
ur_mark(ep)
    struct enode   *ep;
{
    if (ep == NULL)
        return;
    if (ep->nodetype == en_labcon) {
        if (ep->v.i >= 0 && ep->v.i < ur_nlab && !ur_lab[ep->v.i]) {
            ur_lab[ep->v.i] = 1;
            ur_new = 1;
        }
    }
    else if (ep->nodetype == en_add || ep->nodetype == en_sub) {
        ur_mark(ep->v.p[0]);
        ur_mark(ep->v.p[1]);
    }
}

static void
ur_operand(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return;
    switch (ap->mode) {
    case am_direct: case am_immed: case am_xpc:
    case am_indx: case am_indx2: case am_indx3:
        ur_mark(ap->offset);
        break;
    }
}

static void
peep_unreached()
{
    struct ocode   *p, *nx;
    int             live, del;

    ur_nlab = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_asm)
            return;
        if (p->opcode == op_label && (long) p->oper1 >= ur_nlab)
            ur_nlab = (long) p->oper1 + 1;
    }
    if (ur_nlab == 0)
        return;
    ur_lab = (char *) xalloc((int) ur_nlab);
    memset(ur_lab, 0, (size_t) ur_nlab);
    /* the last round, with nothing new to learn, deletes */
    ur_new = 1;
    do {
        del = !ur_new;
        ur_new = 0;
        live = 1;
        for (p = peep_head; p != NULL; p = nx) {
            nx = p->fwd;
            if (p->opcode == op_label) {
                /*
                 * live: 0 dead, 1 code, 2 a jump table may follow (after
                 * a jmp), 3 the same at a label that is used
                 */
                if (ur_lab[(long) p->oper1])
                    live = live >= 2 ? 3 : 1;
                continue;
            }
            if (live >= 2) {
                if (p->opcode == op_dc)
                    live = 2;
                else if (!is_comment(p->opcode))
                    live = live == 3;
            }
            if (live == 0 && p->opcode != op_link && p->opcode != op_unlk
                && !is_comment(p->opcode)) {
                if (del)
                    peep_delete(p);
                continue;
            }
            if (live == 0)
                continue;
            ur_operand(p->oper1);
            ur_operand(p->oper2);
            switch (p->opcode) {
            case op_jmp:
                live = 2;
                break;
            case op_bra: case op_rts: case op_rte: case op_rtr:
                live = 0;
                break;
            }
        }
    } while (!del);
}

/* insert op.l #k,<dst> after p; returns the new instruction */
static struct ocode *
far_insert(p, op, k, dst)
    struct ocode   *p;
    enum e_op       op;
    long            k;
    struct amode   *dst;
{
    struct ocode   *np;

    np = (struct ocode *) xalloc(sizeof(struct ocode));
    np->opcode = op;
    np->length = 4;
    np->oper1 = make_immed(k);
    np->oper2 = dst;
    np->fwd = p->fwd;
    np->back = p;
    if (p->fwd != NULL)
        p->fwd->back = np;
    else
        peep_tail = np;
    p->fwd = np;
    return np;
}

/* is ap d(An) with d out of (d16,An)'s reach?  *off is d */
static int
far_operand(ap, off)
    struct amode   *ap;
    long           *off;
{
    if (ap == NULL || ap->offset == NULL)
        return 0;
    if (ap->mode == am_direct && ap->offset->nodetype == en_autocon)
        *off = frame_disp(icon_unpoison(ap->offset->v.i));
    else if (ap->mode == am_indx && ap->offset->nodetype == en_icon)
        *off = ap->offset->v.i;
    else
        return 0;
    return !d16_ok(*off);
}

/* does ap use address register r? */
static int
far_uses(ap, r)
    struct amode   *ap;
    int             r;
{
    if (ap == NULL)
        return 0;
    switch (ap->mode) {
    case am_direct:
        return ap->offset != NULL && ap->offset->nodetype == en_autocon
            && r == frame_areg();
    case am_areg: case am_ind: case am_ainc: case am_adec:
    case am_indx: case am_indx2:
        return (int) ap->preg == r;
    case am_indx3:
        return (int) ap->preg == r || (int) ap->sreg == r;
    default:
        return 0;
    }
}

/*
 * d(An) past the 16-bit displacement, the last thing before output.
 *   pea d(An)      ->  move.l An,-(A7) / add.l #d,(A7)
 *   lea d(An),Am   ->  move.l An,Am / adda.l #d,Am
 *   op  d(An)      ->  adda.l #d,An / op (An) / suba.l #d,An
 * No register is needed and adda/suba leave the flags alone.
 */
static void
legal_far()
{
    struct ocode   *p, *q;
    struct amode   *ap, *other, *base, *mem;
    long            off;
    int             r, first;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode)
            || p->opcode == op_dc || p->opcode == op_asm
            || p->opcode == op_link || p->opcode == op_unlk)
            continue;
        first = far_operand(p->oper1, &off);
        if (!first && !far_operand(p->oper2, &off))
            continue;
        ap = first ? p->oper1 : p->oper2;
        other = first ? p->oper2 : p->oper1;
        r = ap->mode == am_direct ? frame_areg() : (int) ap->preg;
        base = makeareg((enum e_am) r);
        if (p->opcode == op_pea) {
            p->oper2 = (struct amode *) xalloc(sizeof(struct amode));
            p->oper2->mode = am_adec;
            p->oper2->preg = (enum e_am) 7;
            mem = (struct amode *) xalloc(sizeof(struct amode));
            mem->mode = am_ind;
            mem->preg = (enum e_am) 7;
            p->opcode = op_move;
            p->length = 4;
            p->oper1 = base;
            p = far_insert(p, op_add, off, mem);
            continue;
        }
        if (p->opcode == op_lea) {
            if (equal_address(base, p->oper2)) {
                p->opcode = op_adda;
                p->length = 4;
                p->oper1 = make_immed(off);
                continue;
            }
            p->opcode = op_move;
            p->length = 4;
            p->oper1 = base;
            p = far_insert(p, op_adda, off, copy_addr(p->oper2));
            continue;
        }
        if (p->opcode == op_move && other != NULL && far_uses(other, r)
            && !(first && other->mode == am_areg)) {
            /* both sides use An: through the stack, each on its own */
            mem = (struct amode *) xalloc(sizeof(struct amode));
            mem->mode = am_ainc;
            mem->preg = (enum e_am) 7;
            q = far_insert(p, op_move, 0L, p->oper2);
            q->length = p->length;
            q->oper1 = mem;
            mem = copy_addr(mem);
            mem->mode = am_adec;
            p->oper2 = mem;
            legal_far();        /* the two halves, and the rest */
            return;
        }
        mem = copy_addr(ap);
        mem->mode = am_ind;
        mem->preg = (enum e_am) r;
        mem->offset = NULL;
        if (first)
            p->oper1 = mem;
        else
            p->oper2 = mem;
        q = (struct ocode *) xalloc(sizeof(struct ocode));
        *q = *p;
        p->opcode = op_adda;
        p->length = 4;
        p->oper1 = make_immed(off);
        p->oper2 = base;
        q->back = p;
        q->fwd = p->fwd;
        if (p->fwd != NULL)
            p->fwd->back = q;
        else
            peep_tail = q;
        p->fwd = q;
        /* move.l d(An),An: the old An is gone */
        if (first && q->opcode == op_move && other != NULL
            && other->mode == am_areg && (int) other->preg == r)
            p = q;
        else
            p = far_insert(q, op_suba, off, copy_addr(base));
    }
}

/*
 * Branches reach 32K.  In a function that may be larger, a branch that may
 * have to go further is made to go by a jmp, which every 680x0 has:
 *     bra L                ->  jmp L
 *     beq L                ->  bne Lx / jmp L / Lx:
 *     dbra Dn,L, fblt L    ->  dbra Dn,Ly / bra Lx / Ly: jmp L / Lx:
 * (A dbcc or FBcc has no single opposite.)  Distances are upper bounds, so
 * now and then a branch that would have reached is changed too.  QuickJS's
 * bytecode interpreter is such a function.
 */
#define BRANCH_REACH 32000L

static int      peep_is_labref();
static enum e_op peep_rev_bcc();

/* most bytes the extension words of ap take, once legal_far has run */
static long
branch_ext_max(ap, len)
    struct amode   *ap;
    int             len;
{
    if (ap == NULL)
        return 0L;
    switch (ap->mode) {
    case am_direct:
        return 4L;
    case am_indx:
        return 2L;
    case am_indx2: case am_indx3:
        if (ap->offset == NULL)
            return 2L;
        if (ap->offset->nodetype == en_icon && ap->offset->v.i >= -128L
            && ap->offset->v.i <= 127L)
            return 2L;
        return 10L;
    default:
        return peep_ext_max(ap, len);
    }
}

/* most bytes p assembles to */
static long
branch_insn_max(p)
    struct ocode   *p;
{
    long            n;

    if (p->opcode == op_label || is_comment(p->opcode))
        return 0L;
    if (p->opcode == op_asm) {
        /* no line of assembler is shorter than half its code */
        if (p->oper1 != NULL && p->oper1->offset != NULL
            && p->oper1->offset->v.sp != NULL)
            return 2L * (long) strlen(p->oper1->offset->v.sp) + 16L;
        return 64L;
    }
    if (p->opcode == op_dc)
        return 2L * (p->length > 4 ? (long) p->length : 4L);
    switch (p->opcode) {
    case op_move: case op_movea: case op_moveq: case op_lea: case op_pea:
    case op_add: case op_adda: case op_addq: case op_sub: case op_suba:
    case op_subq: case op_cmp: case op_cmpa: case op_tst: case op_clr:
    case op_jsr: case op_bsr: case op_jmp: case op_bra: case op_rts:
        n = 2L;
        break;
    default:
        n = 4L;
        break;
    }
    return n + branch_ext_max(p->oper1, (int) p->length)
        + branch_ext_max(p->oper2, (int) p->length);
}

/* insert an instruction after p; returns it */
static struct ocode *
branch_insert(p, op, ap)
    struct ocode   *p;
    enum e_op       op;
    struct amode   *ap;
{
    p = far_insert(p, op, 0L, (struct amode *) NULL);
    p->length = 0;
    p->oper1 = ap;
    return p;
}

static int
is_dbcc(op)
    enum e_op       op;
{
    switch (op) {
    case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
    case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
    case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
    case op_dbvs:
        return 1;
    }
    return 0;
}

static void
legal_branches()
{
    struct ocode   *p, *q;
    struct amode   *target;
    enum e_op       rev;
    long           *where;
    long            at, d, lab, lo, hi;
    int             changed, lab_far, lab_on;

    do {
        changed = 0;
        at = 0L;
        lo = 0x7FFFFFFFL;
        hi = -1L;
        for (p = peep_head; p != NULL; p = p->fwd) {
            at += branch_insn_max(p);
            if (p->opcode == op_label) {
                lab = (long) p->oper1;
                if (lab < lo)
                    lo = lab;
                if (lab > hi)
                    hi = lab;
            }
        }
        if (at <= BRANCH_REACH || hi < 0L)
            return;
        where = (long *) xalloc((int) ((hi - lo + 1L) * sizeof(long)));
        for (lab = lo; lab <= hi; lab++)
            where[lab - lo] = -1L;
        at = 0L;
        for (p = peep_head; p != NULL; p = p->fwd) {
            if (p->opcode == op_label)
                where[(long) p->oper1 - lo] = at;
            at += branch_insn_max(p);
        }
        at = 0L;
        for (p = peep_head; p != NULL; p = q) {
            q = p->fwd;
            target = is_dbcc(p->opcode) ? p->oper2 : p->oper1;
            d = branch_insn_max(p);
            if ((p->opcode == op_bra || peep_is_bcc(p->opcode)
                 || is_dbcc(p->opcode)) && peep_is_labref(target)) {
                lab = target->offset->v.i;
                if (lab >= lo && lab <= hi && where[lab - lo] >= 0L
                    && (where[lab - lo] - at > BRANCH_REACH
                        || at - where[lab - lo] > BRANCH_REACH)) {
                    changed = 1;
                    if (p->opcode == op_bra)
                        p->opcode = op_jmp;
                    else {
                        lab_on = nextlabel++;
                        rev = is_dbcc(p->opcode) ? op_bra
                            : peep_rev_bcc(p->opcode);
                        if (rev != op_bra) {
                            p->opcode = rev;
                            p->oper1 = make_label(lab_on);
                        }
                        else {
                            lab_far = nextlabel++;
                            if (is_dbcc(p->opcode))
                                p->oper2 = make_label(lab_far);
                            else
                                p->oper1 = make_label(lab_far);
                            p = branch_insert(p, op_bra, make_label(lab_on));
                            p = branch_insert(p, op_label,
                                              (struct amode *) lab_far);
                        }
                        p = branch_insert(p, op_jmp, target);
                        p = branch_insert(p, op_label,
                                          (struct amode *) lab_on);
                    }
                }
            }
            at += d;
        }
    } while (changed);
}

void
flush_peep()

/*
 * output all code and labels in the peep list.
 */
{
    int             nflush;

    fix_word_tables();
    if (Options.Optimize) {
        peep_unreached();
        opt3();     /* do the peephole optimizations */
        peep_unreached();
    }
    else
        legal_autocon();
    /*
     * Push-safe frameless leaves: drop link/unlk and retarget params
     * to A7 only when the body never changes SP (no jsr/bsr/pea/-(A7)
     * except prologue/epilogue movem). Must run after opt3 - peep_move
     * can turn stack moves into pea.
     */
    if (Options.Optimize)
        opt_omit_frame();
    if (frame_pseudo) {
        struct ocode   *p;

        /* A5 holds a variable: the frame had to become d(A7) */
        for (p = peep_head; p != NULL; p = p->fwd)
            if (p->opcode == op_link || p->opcode == op_unlk) {
                fprintf(stderr, "AC internal error: %s: stack depth not "
                        "followed, frame kept in A5 (use -O0)\n",
                        lastfunc != NULL ? lastfunc->name : "?");
                ++total_errors;
                break;
            }
    }
    if (Options.Optimize)
        peep_defer_pop();
    legal_far();
    peep_movem1();
    if (func_final_flush)
        pool_pcrel();
    legal_branches();
    nflush = 0;
    while (peep_head != NULL) {
        if (++nflush > 100000)
            break;
        if (peep_head->opcode == op_label)
            put_label((long) (peep_head->oper1));
        else
            put_ocode(peep_head);
        peep_head = peep_head->fwd;
    }
    peep_head = peep_tail = NULL;
    frame_pseudo = 0;
    if (func_final_flush) {
        dump_owned_lits();
        func_final_flush = 0;
    }
    /* Survive Amiga guru mid-TU: keep .s durable for bootstrap bisect. */
    if (output != NULL)
        fflush(output);
}

/*
 * Push-safe frameless leaf: omit link/unlk when params can live at A7.
 * Unsafe if the body pushes (calls, pea, -(A7)) - A5 stays fixed across
 * those, A7 does not.  Earlier unrestricted omit broke ac-self2.
 */
static int
frame_ref_neg(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return 0;
    if ((int) ap->preg != frame_areg())
        return 0;
    if (ap->mode == am_indx || ap->mode == am_indx2 || ap->mode == am_indx3) {
        if (ap->offset != NULL && ap->offset->nodetype == en_icon
            && ap->offset->v.i < 0)
            return 1;
    }
    if (ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_autocon && ap->offset->v.i < 0)
        return 1;
    return 0;
}

static void
rewrite_frame_ap(ap, k)
    struct amode   *ap;
    int             k;
{
    long            off;
    struct enode   *ep;

    if (ap == NULL)
        return;
    if ((int) ap->preg != frame_areg())
        return;
    if (ap->mode == am_indx || ap->mode == am_indx2 || ap->mode == am_indx3) {
        if (ap->offset != NULL && ap->offset->nodetype == en_icon) {
            off = ap->offset->v.i;
            if (off > 0) {
                /* New node: copy_addr shares offset pointers. */
                ep = (struct enode *) xalloc(sizeof(struct enode));
                *ep = *ap->offset;
                ep->v.i = off - 4L + (4L * (long) k);
                ap->offset = ep;
            }
            ap->preg = (enum e_am) 7;
        }
        return;
    }
    if (ap->mode == am_immed && ap->offset != NULL
        && ap->offset->nodetype == en_autocon) {
        off = ap->offset->v.i;
        if (off > 0) {
            ep = (struct enode *) xalloc(sizeof(struct enode));
            *ep = *ap->offset;
            ep->v.i = off - 4L + (4L * (long) k);
            ap->offset = ep;
        }
        ap->preg = (enum e_am) 7;
    }
}

static int
pushes_stack(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return 0;
    if (ap->mode == am_adec && (int) ap->preg == 7)
        return 1;
    return 0;
}

static int
touches_sp(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return 0;
    if ((int) ap->preg != 7)
        return 0;
    if (ap->mode == am_areg || ap->mode == am_ainc || ap->mode == am_adec
        || ap->mode == am_indx || ap->mode == am_indx2 || ap->mode == am_indx3)
        return 1;
    return 0;
}

static void
peep_delete(ip)
    struct ocode   *ip;
{
    if (ip->back != NULL)
        ip->back->fwd = ip->fwd;
    else
        peep_head = ip->fwd;
    if (ip->fwd != NULL)
        ip->fwd->back = ip->back;
    else
        peep_tail = ip->back;
}

/*
 * Frame omission for functions that call (link A5,#0: no locals).
 * Parameters n(A5) become n-4+D(A7), D being the bytes pushed at that
 * point (saved registers, arguments, pea, temporaries).  D is followed
 * through the code; every branch, jump table entry and fall-through
 * into a label must agree on it.  SAS/C never links: 6 bytes and the
 * link/unlk time per function.
 */
/*
 * -math=68881 result slots (fpu_dresult marks the store tempflag 2: a
 * fresh slot read once, by the next instruction(s)):
 *   fmove.d FP0,X / fmove.d X,FP0            ->  (nothing)
 *   fmove.d FP0,X / move.l X+4,-(A7) / move.l X,-(A7)
 *                                            ->  fmove.d FP0,-(A7)
 *   fmove.s FP0,Dn / fmove.s Dn,FP0 (Dn dead) ->  (nothing)
 * and, for any float result,
 *   fmove.s FP0,Dn / move.l Dn,M  (Dn dead)  ->  fmove.s FP0,M
 * The pushes and fmove.s stores are exact.  Dropping a reload keeps FP0 at
 * FPU precision (80-bit on a 68881/2/040, 64-bit on the 68080) where the
 * store rounded to double: SAS/C's behaviour; -fpstrict keeps it.
 */
extern int      fpu_strict;
static int
fpu_slot(ap, preg, off)
    struct amode   *ap;
    int            *preg;
    long           *off;
{
    if (ap == NULL || ap->mode != am_indx || ap->offset == NULL
        || ap->offset->nodetype != en_icon)
        return 0;
    *preg = (int) ap->preg;
    *off = ap->offset->v.i;
    return 1;
}

static int
is_fp0(ap)
    struct amode   *ap;
{
    return ap != NULL && ap->mode == am_fpreg && (int) ap->preg == 0;
}

static int
is_push(ap)
    struct amode   *ap;
{
    return ap != NULL && ap->mode == am_adec && (int) ap->preg == 7;
}

static void
peep_fpu_slots()
{
    struct ocode   *p, *q, *r;
    int             b, b1, b2;
    long            x, o1, o2;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode != op_fpmove)
            continue;
        q = peep_next(p);
        if (q == NULL)
            continue;
        /* fmove.s FP0,Dn / fmove.s Dn,FP0 (Dn dead): FPU precision kept */
        if (!fpu_strict && p->length == FP_S && is_fp0(p->oper1)
            && p->oper2 != NULL && p->oper2->mode == am_dreg
            && q->opcode == op_fpmove && q->length == FP_S
            && is_fp0(q->oper2) && q->oper1 != NULL
            && q->oper1->mode == am_dreg && q->oper1->preg == p->oper2->preg
            && peep_dreg_dead(q, (int) p->oper2->preg)) {
            peep_delete(q);
            peep_delete(p);
            continue;
        }
        if (p->length == FP_S && is_fp0(p->oper1) && p->oper2 != NULL
            && p->oper2->mode == am_dreg && q->opcode == op_move
            && q->length == 4 && q->oper1 != NULL
            && q->oper1->mode == am_dreg && q->oper1->preg == p->oper2->preg
            && q->oper2 != NULL && q->oper2->mode != am_dreg
            && q->oper2->mode != am_areg
            && !peep_mentions_d(q->oper2, (int) p->oper2->preg)
            && peep_dreg_dead(q, (int) p->oper2->preg)) {
            p->oper2 = q->oper2;
            peep_delete(q);
            continue;
        }
        if (p->length != FP_D || !is_fp0(p->oper1) || p->oper2 == NULL
            || p->oper2->tempflag != 2 || !fpu_slot(p->oper2, &b, &x))
            continue;
        if (!fpu_strict && q->opcode == op_fpmove && q->length == FP_D
            && is_fp0(q->oper2) && equal_address(q->oper1, p->oper2)) {
            peep_delete(q);
            peep_delete(p);
            continue;
        }
        r = peep_next(q);
        if (r != NULL && q->opcode == op_move && q->length == 4
            && r->opcode == op_move && r->length == 4
            && is_push(q->oper2) && is_push(r->oper2)
            && fpu_slot(q->oper1, &b1, &o1) && fpu_slot(r->oper1, &b2, &o2)
            && b1 == b && b2 == b && o1 == x + 4
            && o2 == (b == 7 ? o1 : x)) {
            /* the store of FP0 becomes the push; both moves go */
            p->oper2 = q->oper2;
            peep_delete(r);
            peep_delete(q);
        }
    }
}

/*
 * Right operands in FP1 (not -fpstrict).  fpu_binary evaluates the right
 * side first and parks it (a float in a data register, a double in a
 * marked slot) while the left side is computed in FP0:
 *   fmove.s FP0,Dn  ...left in FP0...  fop.s Dn,FP0     (Dn dead)
 *   fmove.d FP0,X   ...left in FP0...  fop.d X,FP0      (X single use)
 * becomes fmove.x FP0,FP1 ... fop.x FP1,FP0, keeping FPU precision as
 * SAS/C does.  The stretch between must be straight-line code that does
 * not touch FP1 (or Dn); FP1 is scratch, so a call in it stops the
 * rewrite.  Walking backwards rewrites inner expressions first, so an
 * outer one whose stretch now uses FP1 is left alone.
 */
static int
is_fp1(ap)
    struct amode   *ap;
{
    return ap != NULL && ap->mode == am_fpreg && (int) ap->preg == 1;
}

static int
fp1_barrier(p)
    struct ocode   *p;
{
    switch (p->opcode) {
    case op_label: case op_bra: case op_jmp: case op_jsr: case op_bsr:
    case op_rts: case op_rte: case op_rtr: case op_asm: case op_dc:
    case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
    case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
    case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
    case op_dbvs: case op_movem:
        return 1;
    default:
        return peep_is_bcc(p->opcode);
    }
}

static int
fp_dyadic(op)
    enum e_op       op;
{
    return op == op_fpadd || op == op_fpsub || op == op_fpmul
        || op == op_fpdiv || op == op_fpcmp;
}

static void
peep_fpu_fp1()
{
    struct ocode   *p, *q;
    int             n, r, isd;

    if (fpu_strict)
        return;
    for (p = peep_tail; p != NULL; p = p->back) {
        if (p->opcode != op_fpmove || !is_fp0(p->oper1) || p->oper2 == NULL)
            continue;
        if (p->length == FP_S && p->oper2->mode == am_dreg) {
            isd = 0;
            r = (int) p->oper2->preg;
        }
        else if (p->length == FP_D && p->oper2->tempflag == 2) {
            isd = 1;
            r = -1;
        }
        else
            continue;
        for (q = p->fwd, n = 0; q != NULL && n < 80; q = q->fwd, n++) {
            if (is_comment(q->opcode))
                continue;
            if (fp_dyadic(q->opcode) && q->length == p->length
                && is_fp0(q->oper2) && equal_address(q->oper1, p->oper2))
                break;
            if (fp1_barrier(q) || is_fp1(q->oper1) || is_fp1(q->oper2)
                || (isd && (equal_address(q->oper1, p->oper2)
                            || equal_address(q->oper2, p->oper2)))
                || (!isd && (peep_mentions_d(q->oper1, r)
                             || peep_mentions_d(q->oper2, r)))) {
                q = NULL;
                break;
            }
        }
        if (q == NULL || n >= 80)
            continue;
        if (!isd && !peep_dreg_dead(q, r))
            continue;
        /*
         * fmove.s FP0,Dn / fmove.s L,FP0 / fadd.s Dn,FP0 (or fmul): the
         * right operand is already in FP0, so  fadd.s L,FP0.
         */
        if ((q->opcode == op_fpadd || q->opcode == op_fpmul)
            && peep_next(p) != NULL && peep_next(peep_next(p)) == q) {
            struct ocode   *ld = peep_next(p);

            if (ld->opcode == op_fpmove && ld->length == p->length
                && is_fp0(ld->oper2) && ld->oper1 != NULL
                && ld->oper1->mode != am_fpreg) {
                q->oper1 = ld->oper1;
                peep_delete(ld);
                peep_delete(p);
                p = q;      /* the loop steps back from here */
                continue;
            }
        }
        p->length = FP_X;
        p->oper2 = copy_addr(p->oper1);
        p->oper2->preg = (enum e_am) 1;
        q->length = FP_X;
        q->oper1 = copy_addr(p->oper2);
    }
}

/* bra L / ... L: rts  ->  rts  (the epilogue left after frame omission) */
static void
peep_bra_rts()
{
    struct ocode   *p, *q;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode != op_bra || p->oper1 == NULL
            || p->oper1->mode != am_direct || p->oper1->offset == NULL
            || p->oper1->offset->nodetype != en_labcon)
            continue;
        for (q = peep_head; q != NULL; q = q->fwd)
            if (q->opcode == op_label
                && (long) q->oper1 == p->oper1->offset->v.i)
                break;
        while (q != NULL && (q->opcode == op_label || is_comment(q->opcode)))
            q = q->fwd;
        if (q != NULL && q->opcode == op_rts) {
            p->opcode = op_rts;
            p->oper1 = NULL;
            p->length = 0;
        }
    }
}

static long    *of_lab;
static long     of_nlab;
static long     of_n;       /* bytes of locals the link reserved */
static int      of_bad;

static void
of_mark(lab, d)
    long            lab, d;
{
    if (lab < 0 || lab >= of_nlab) {
        of_bad = 1;
        return;
    }
    if (of_lab[lab] == -1L)
        of_lab[lab] = d;
    else if (of_lab[lab] != d)
        of_bad = 1;
}

static int
of_labref(ap, plab)
    struct amode   *ap;
    long           *plab;
{
    struct enode   *ep;

    if (ap == NULL || (ap->mode != am_direct && ap->mode != am_immed))
        return 0;
    ep = ap->offset;
    /* DC.w Lcase-Ltab in a PC-relative jump table */
    if (ep != NULL && ep->nodetype == en_sub && ep->v.p[0] != NULL)
        ep = ep->v.p[0];
    if (ep == NULL || ep->nodetype != en_labcon)
        return 0;
    *plab = ep->v.i;
    return 1;
}

static long
of_push_bytes(len)
    int             len;
{
    if (len == FP_D)
        return 8L;              /* fmove.d FPn,-(A7) */
    if (len == 4 || len == FP_S)
        return 4L;
    return 2L;                  /* a byte push moves A7 by 2 */
}

static int
of_mask_count(ap)
    struct amode   *ap;
{
    int             m, n;

    n = 0;
    for (m = (int) (long) ap->offset; m != 0; m >>= 1)
        if (m & 1)
            ++n;
    return n;
}

/* A5 operand -> A7 at depth d; 0 if it cannot be expressed */
static int
of_rewrite(pap, d)
    struct amode  **pap;
    long            d;
{
    struct amode   *ap;
    struct enode   *ep;
    long            off;

    ap = *pap;
    if (ap != NULL && ap->mode == am_indx3 && (int) ap->sreg == frame_areg())
        return 0;           /* the frame register as an index */
    if (ap != NULL && (ap->mode == am_direct || ap->mode == am_immed)
        && ap->offset != NULL && ap->offset->nodetype == en_autocon) {
        /* off(A5) printed from the offset (preg unset): param address */
        if (ap->mode == am_immed)
            return 0;
        off = ap->offset->v.i;
        if (off == 0 || (off < 0 && -off > of_n))
            return 0;
        off = (off > 0 ? off - 4L : off) + of_n + d;
        if (off > 32767L)
            return 0;
        ap = copy_addr(ap);
        ap->mode = am_indx;
        ap->offset = makenode(en_icon, off, NULL);
        ap->preg = (enum e_am) 7;
        *pap = ap;
        return 1;
    }
    if (ap == NULL || (int) ap->preg != frame_areg())
        return 1;
    switch (ap->mode) {
    case am_areg: case am_ind: case am_ainc: case am_adec:
        return 0;           /* A5 used as a register */
    case am_indx: case am_indx2: case am_indx3:
        break;
    default:
        return 1;           /* D5, #constant, mask, ...: not the frame */
    }
    if (ap->offset == NULL || ap->offset->nodetype != en_icon)
        return 0;
    off = ap->offset->v.i;
    if (off == 0 || (off < 0 && -off > of_n))
        return 0;
    /* params sit above the return address; locals in the N bytes below */
    off = (off > 0 ? off - 4L : off) + of_n + d;
    if (ap->mode != am_indx && ap->mode != am_immed
        && (off < -128L || off > 127L))
        return 0;
    if (off > 32767L)
        return 0;
    ap = copy_addr(ap);
    ep = (struct enode *) xalloc(sizeof(struct enode));
    *ep = *(*pap)->offset;
    ep->v.i = off;
    ap->offset = ep;
    ap->preg = (enum e_am) 7;
    *pap = ap;
    return 1;
}


/* the deepest local offset ap reaches (0: none) */
static long
of_local_depth(ap)
    struct amode   *ap;
{
    if (ap == NULL || ap->offset == NULL)
        return 0;
    if ((ap->mode == am_direct || ap->mode == am_immed)
        && ap->offset->nodetype == en_autocon && ap->offset->v.i < 0)
        return -ap->offset->v.i;
    if ((ap->mode == am_indx || ap->mode == am_indx2 || ap->mode == am_indx3)
        && (int) ap->preg == frame_areg()
        && ap->offset->nodetype == en_icon && ap->offset->v.i < 0)
        return -ap->offset->v.i;
    return 0;
}

static void
of_sp_adjust(p, k)
    struct ocode   *p;
    long            k;
{
    if (k >= -8L && k <= 8L) {
        p->opcode = k > 0 ? op_addq : op_subq;
        p->length = 2;
        p->oper1 = make_immed(k > 0 ? k : -k);
    }
    else {
        p->opcode = op_lea;
        p->length = 0;
        p->oper1 = make_indx(7, k);
    }
    p->oper2 = makeareg((enum e_am) 7);
}

static void
opt_omit_frame_calls(linkp, unlkp)
    struct ocode   *linkp, *unlkp;
{
    struct ocode   *p;
    long            d, k, lab, maxlab, after, djmp;
    int             live, pass, unknown, skipping;
    long            nknown, lastknown;
    struct amode   *a1, *a2;

    /*
     * Any link size: locals the allocator put in registers leave a frame
     * nothing uses; a real local is an off(A5) with off <= 0, which
     * of_rewrite refuses.
     */
    if ((Options.Frame != 5 && !frame_pseudo) || linkp->oper2 == NULL
        || linkp->oper2->mode != am_immed || linkp->oper2->offset == NULL
        || linkp->oper2->offset->nodetype != en_icon)
        return;
    of_n = -linkp->oper2->offset->v.i;
    if (of_n < 0 || of_n > 32767L)
        return;
    /*
     * Only the locals the code still reaches need room: the allocator's
     * registers and dead slots leave the rest of the link size unused.
     * Every object is reached at or above its base.
     */
    k = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode)
            || p == linkp || p == unlkp)
            continue;
        if ((d = of_local_depth(p->oper1)) > k)
            k = d;
        if ((d = of_local_depth(p->oper2)) > k)
            k = d;
    }
    if (k > of_n)
        return;
    of_n = (k + 1) & ~1L;
    /* -g describes locals at d(A5) */
    if (of_n > 0 && Options.Debug)
        return;
    /*
     * lea -N(A7),A7 / lea N(A7),A7 are 8 bytes against 6 for link/unlk:
     * worth it when A5 holds a variable, or N fits subq/addq.
     */
    if (of_n > 8 && !frame_pseudo)
        return;
    maxlab = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_link && p != linkp)
            return;
        if (p->opcode == op_unlk && p != unlkp)
            return;
        if (p->opcode == op_asm)
            return;
        if (p->opcode == op_label && (long) p->oper1 > maxlab)
            maxlab = (long) p->oper1;
    }
    of_nlab = maxlab + 1;
    of_lab = (long *) xalloc((int) (sizeof(long) * of_nlab));

    /*
     * Passes 0-2 only record depths (a label reached first by a later
     * backward branch is learnt on the next pass; pass 1 repeats while
     * it learns labels, for nested rotated loops); pass 3 rewrites.
     */
    for (lab = 0; lab < of_nlab; lab++)
        of_lab[lab] = -1L;
    lastknown = -1;
    for (pass = 0; pass < 4; pass++) {
        of_bad = 0;
        unknown = 0;
        d = 0;
        djmp = -1;      /* no jmp followed yet */
        live = 1;
        skipping = 0;
        for (p = peep_head; p != NULL && !of_bad; p = p->fwd) {
            if (is_comment(p->opcode))
                continue;
            if (p->opcode == op_label) {
                lab = (long) p->oper1;
                if (live && !skipping)
                    of_mark(lab, d);
                else if (lab >= 0 && lab < of_nlab && of_lab[lab] != -1L)
                    d = of_lab[lab];
                else {
                    skipping = 1;
                    continue;
                }
                skipping = 0;
                live = 1;
                continue;
            }
            if (p->opcode == op_dc) {
                /*
                 * jump table: its labels have the dispatch depth, known
                 * only once the jmp before it was followed
                 */
                if (djmp < 0) {
                    unknown = 1;
                    continue;
                }
                if (of_labref(p->oper1, &lab))
                    of_mark(lab, djmp);
                if (of_labref(p->oper2, &lab))
                    of_mark(lab, djmp);
                continue;
            }
            if (skipping) {
                unknown = 1;
                if (p->opcode == op_jmp || p->opcode == op_jsr)
                    djmp = -1;  /* its table's depth is unknown too */
                continue;
            }
            if (p->opcode == op_jmp || p->opcode == op_jsr)
                djmp = d;
            if (p == linkp || p == unlkp) {
                if (p == unlkp && d != 0)
                    of_bad = 1;
                continue;
            }
            if (!live) {
                of_bad = 1;     /* code no label reaches */
                break;
            }
            /* operands: the source before its own (A7)+, dest after */
            after = d;
            if (p->oper1 != NULL && p->oper1->mode == am_ainc
                && (int) p->oper1->preg == 7) {
                if (p->opcode == op_movem)
                    after = d - 4L * of_mask_count(p->oper2);
                else
                    after = d - of_push_bytes(p->length);
            }
            if (pass == 3) {
                a1 = p->oper1;
                a2 = p->oper2;
                if (!of_rewrite(&a1, d) || !of_rewrite(&a2, after)) {
                    of_bad = 1;
                    break;
                }
                p->oper1 = a1;
                p->oper2 = a2;
            }
            else {
                a1 = p->oper1;      /* of_rewrite works on copies */
                a2 = p->oper2;
                if (!of_rewrite(&a1, d) || !of_rewrite(&a2, after))
                    of_bad = 1;
            }
            d = after;
            /* stack effects */
            if (p->oper2 != NULL && p->oper2->mode == am_adec
                && (int) p->oper2->preg == 7) {
                if (p->opcode == op_movem)
                    d += 4L * of_mask_count(p->oper1);
                else
                    d += of_push_bytes(p->length);
            }
            else if (p->opcode == op_pea)
                d += 4;
            else if (p->oper2 == NULL && p->oper1 != NULL
                     && p->oper1->mode == am_adec
                     && (int) p->oper1->preg == 7)
                d += of_push_bytes(p->length);  /* clr.l -(A7) */
            else if (p->oper2 != NULL && p->oper2->mode == am_areg
                     && (int) p->oper2->preg == 7) {
                unsigned long   u;

                if ((p->opcode == op_add || p->opcode == op_addq
                     || p->opcode == op_adda || p->opcode == op_sub
                     || p->opcode == op_subq || p->opcode == op_suba)
                    && peep_imm32(p->oper1, &u)) {
                    k = (u & 0x80000000UL) ? -(long) (~u & 0xFFFFFFFFUL) - 1L
                        : (long) u;
                    if (p->opcode == op_sub || p->opcode == op_subq
                        || p->opcode == op_suba)
                        k = -k;
                    d -= k;
                }
                else if (p->opcode == op_lea && p->oper1 != NULL
                         && p->oper1->mode == am_indx
                         && (int) p->oper1->preg == 7
                         && p->oper1->offset != NULL
                         && p->oper1->offset->nodetype == en_icon)
                    d -= p->oper1->offset->v.i;
                else
                    of_bad = 1;
            }
            else if (p->oper1 != NULL && p->oper1->mode == am_areg
                     && (int) p->oper1->preg == 7 && p->oper2 != NULL
                     && p->opcode != op_move && p->opcode != op_cmp
                     && p->opcode != op_cmpa)
                of_bad = 1;     /* exg and the like */
            if (d < 0)
                of_bad = 1;
            switch (p->opcode) {
            case op_bra:
                if ((lab = peep_target(p)) < 0)
                    of_bad = 1;
                else
                    of_mark(lab, d);
                live = 0;
                break;
            case op_jmp:
            case op_rts:
            case op_rte:
            case op_rtr:
                live = 0;
                break;
            default:
                if (peep_is_bcc(p->opcode)
                    || p->opcode == op_dbra || p->opcode == op_dbf
                    || p->opcode == op_dbt) {
                    a1 = p->opcode == op_dbra || p->opcode == op_dbf
                        || p->opcode == op_dbt ? p->oper2 : p->oper1;
                    if (of_labref(a1, &lab))
                        of_mark(lab, d);
                    else
                        of_bad = 1;
                }
                break;
            }
        }
        if (of_bad)
            return;     /* the check passes change nothing */
        /*
         * Labels still unknown are unreachable (every reachable branch
         * recorded its depth): that code never runs and is left as is.
         * Check again only while passes learn new labels.
         */
        nknown = 0;
        for (lab = 0; lab < of_nlab; lab++)
            if (of_lab[lab] != -1L)
                ++nknown;
        if (pass < 2 && (!unknown || nknown == lastknown))
            pass = 2;   /* rewrite next */
        else if (pass == 1)
            pass = 0;   /* learnt more: another learning pass */
        lastknown = nknown;
    }
    if (of_n == 0) {
        peep_delete(linkp);
        peep_delete(unlkp);
        peep_bra_rts();
        return;
    }
    /* link A5,#-N -> subq/lea -N(A7),A7; unlk A5 -> addq/lea N(A7),A7 */
    of_sp_adjust(linkp, -of_n);
    of_sp_adjust(unlkp, of_n);
}

/* the placeholder frame register becomes A5 again (frame_pseudo) */
static void
of_frame_a5(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return;
    if ((int) ap->preg == AREG_FRAME && ap->mode != am_dreg
        && ap->mode != am_immed
        && ap->mode != am_direct && ap->mode != am_mask
        && ap->mode != am_freg && ap->mode != am_pair
        && ap->mode != am_fpreg)
        ap->preg = (enum e_am) 5;
}

static void
of_keep_link()
{
    struct ocode   *p;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode)
            || p->opcode == op_dc)
            continue;
        of_frame_a5(p->oper1);
        of_frame_a5(p->oper2);
    }
    frame_pseudo = 0;
}

void
opt_omit_frame()
{
    struct ocode   *p;
    struct ocode   *linkp;
    struct ocode   *unlkp;
    int             k;
    int             m;
    int             blocked;
    int             saw_prologue_movem;

    linkp = NULL;
    unlkp = NULL;
    blocked = 0;
    saw_prologue_movem = 0;
    /*
     * A5 left free by the allocator: the frame may stay a link A5 (the
     * A7 rewrite below still runs, on A5, where it is no longer).
     */
    if (frame_pseudo && !(save_mask & (1 << 13)))
        of_keep_link();
    k = 0;
    for (m = save_mask; m != 0; m >>= 1) {
        if (m & 1)
            ++k;
    }

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_link)
            linkp = p;
        else if (p->opcode == op_unlk)
            unlkp = p;
        if (p->opcode == op_label || p->opcode == op_comment
            || p->opcode == op_dline)
            continue;
        /*
         * jsr/bsr push a return address - SP-relative params would move.
         * Even a zero-arg call is unsafe without a frame pointer.
         */
        if (p->opcode == op_jsr || p->opcode == op_bsr)
            blocked = 1;
        if (frame_ref_neg(p->oper1) || frame_ref_neg(p->oper2))
            blocked = 1;
        if (p->opcode == op_pea)
            blocked = 1;
        if (pushes_stack(p->oper1) || pushes_stack(p->oper2)) {
            /* Allow the single prologue movem.l mask,-(A7) after link. */
            if (p->opcode == op_movem && !saw_prologue_movem
                && p->back != NULL && p->back->opcode == op_link)
                saw_prologue_movem = 1;
            else if (p->opcode == op_movem && p->oper2 != NULL
                     && p->oper2->mode == am_ainc)
                ; /* epilogue restore */
            else
                blocked = 1;
        }
        /*
         * Any other A7 write (addq to SP, etc.) also shifts params.
         */
        if (p->opcode != op_link && p->opcode != op_unlk
            && p->opcode != op_movem) {
            if (touches_sp(p->oper1) && p->oper2 != NULL)
                blocked = 1;
            if (touches_sp(p->oper2)
                && (p->opcode == op_add || p->opcode == op_sub
                    || p->opcode == op_addq || p->opcode == op_subq
                    || p->opcode == op_lea || p->opcode == op_move))
                blocked = 1;
        }
        if (p->opcode != op_link && p->opcode != op_unlk) {
            if (p->oper1 != NULL && p->oper1->mode == am_areg
                && (int) p->oper1->preg == frame_areg())
                blocked = 1;
            if (p->oper2 != NULL && p->oper2->mode == am_areg
                && (int) p->oper2->preg == frame_areg())
                blocked = 1;
        }
    }

    if (linkp == NULL || unlkp == NULL)
        return;
    if (blocked) {
        opt_omit_frame_calls(linkp, unlkp);
        return;
    }

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p == linkp || p == unlkp)
            continue;
        if (p->opcode == op_label || p->opcode == op_comment
            || p->opcode == op_dline)
            continue;
        rewrite_frame_ap(p->oper1, k);
        rewrite_frame_ap(p->oper2, k);
    }

    peep_delete(linkp);
    peep_delete(unlkp);
    peep_bra_rts();
}

static int
peep_amode_has_dreg(ap, r)
    struct amode   *ap;
    int             r;
{
    if (ap == NULL)
        return 0;
    if (ap->mode == am_dreg && (int) ap->preg == r)
        return 1;
    if ((ap->mode == am_indx2 || ap->mode == am_indx3)
        && (int) ap->sreg == r)
        return 1;
    return 0;
}

/*
 * True if Dr is read after ip.  Labels are treated as live.
 * move.l D3,D0 / move.l D0,D1 / add.l D1,D0  must not drop the first
 * move: D0 is the *255 accumulator (backdrop y*255 used stale dy).
 */
static int
peep_dreg_used_after(ip, r)
    struct ocode   *ip;
    int             r;
{
    struct ocode   *p;

    p = ip->fwd;
    while (p != NULL) {
        if (p->opcode == op_label)
            return 1;
        if (peep_amode_has_dreg(p->oper1, r))
            return 1;
        if (peep_amode_has_dreg(p->oper2, r))
            return 1;
        p = p->fwd;
    }
    return 0;
}

void
peep_move(ip)

/*
 * peephole optimization for move instructions. makes quick immediates when
 * possible. changes move #0,d to clr d. changes long moves to address
 * registers to short when possible. changes move immediate to stack to pea.
 * Collapses move.l <ea>,Dn / move.l Dn,An into move.l <ea>,An.
 */
    struct ocode   *ip;
{
    struct ocode   *prev;
    struct ocode   *nxt;
    struct ocode   *scan;
    struct enode   *ep;

    /*
     * move.l <ea>,Dn ; move.l Dn,An  ->  move.l <ea>,An
     * move.l <ea>,Dn ; move.l Dn,Dm  ->  move.l <ea>,Dm  (Dn scratch)
     * Common make_legal / temp_data shuffle; saves 2-4 bytes each.
     */
    /*
     * Only fold when Dn is scratch (D0-D1).  Folding a live D2-D7 into
     * move <ea>,An drops the Dn value and corrupts later uses.
     */
    if (ip->length == 4
        && ip->oper1 != NULL && ip->oper2 != NULL
        && ip->oper2->mode == am_dreg
        && (int) ip->oper2->preg <= 1
        && ip->fwd != NULL && ip->fwd->opcode == op_move
        && ip->fwd->length == 4
        && ip->fwd->oper1 != NULL && ip->fwd->oper2 != NULL
        && ip->fwd->oper1->mode == am_dreg
        && ip->fwd->oper1->preg == ip->oper2->preg
        && (ip->fwd->oper2->mode == am_areg
            || ip->fwd->oper2->mode == am_dreg)
        && !peep_dreg_used_after(ip->fwd, (int) ip->oper2->preg)) {
        ip->oper2 = ip->fwd->oper2;
        peep_delete(ip->fwd);
        /* Fall through - may become moveq / lea on the folded insn. */
    }

    if (ip->oper1 == NULL || ip->oper2 == NULL)
        return;

    if (ip->oper1->mode == am_dreg && ip->oper2->mode == am_dreg
        && ip->oper1->preg == ip->oper2->preg) {
        peep_delete(ip);
        return;
    }

    if (ip->oper1->mode != am_immed) {
        if (ip->oper1->mode == am_ainc) {   /* move (A7)+,xxxx  */
            prev = ip->back;
            while (prev != NULL && is_comment(prev->opcode))
                prev = prev->back;
            /*
             * Helpers leave the result on the stack; do not fold a
             * pop that follows jsr/bsr .lmulu/.ldivs.
             */
            if (prev != NULL && (prev->opcode == op_jsr
                                 || prev->opcode == op_bsr))
                return;
            /*
             * A temp_data spill after jsr looks like
             * move.l D0,-(A7) / move.l (A7)+,D0 and used to fold
             * to move.l D0,D0, dropping the helper result.
             * Refuse the fold if a call sits between pop and push.
             */
            scan = prev;
            while (scan != NULL) {
                if (is_comment(scan->opcode)) {
                    scan = scan->back;
                    continue;
                }
                if (scan->opcode == op_jsr || scan->opcode == op_bsr)
                    return;
                if (scan->opcode == op_label)
                    break;
                if (scan->opcode == op_move && scan->length == ip->length
                    && scan->oper2 != NULL
                    && scan->oper2->mode == am_adec
                    && ip->oper1->preg == scan->oper2->preg)
                    break;
                scan = scan->back;
            }
            if (prev != NULL) {
                if (prev->opcode == op_pea && ip->oper2->mode == am_areg) {
                    if (ip->length == 4) {
                        prev->opcode = op_lea;
                        prev->oper2 = ip->oper2;
                        peep_delete(ip);     /* keeps comments / DEBUGLINE between */
                    }
                }
                if (prev->opcode == op_move && prev->length == ip->length) {
                    if (prev->oper2->mode == am_adec) {
                        if (ip->oper1->preg == prev->oper2->preg) {
                            prev->oper2 = ip->oper2;
                            peep_delete(ip);     /* keeps comments / DEBUGLINE between */
                        }
                    }
                }
            }
            return;
        }

        if (ip->oper1->mode != am_dreg && ip->oper1->mode != am_areg)
            return;
        if (ip->oper2->mode != am_dreg && ip->oper2->mode != am_areg)
            return;

        prev = ip->back;
        while (prev != NULL && is_comment(prev->opcode))
            prev = prev->back;

        if (prev == NULL || prev->opcode != op_move)
            return;

        if ( ip->length == prev->length &&
            equal_address(ip->oper1, prev->oper1) &&    /* move.l A0,D0 */
            equal_address(ip->oper2, prev->oper2)) {    /* move.l A0,D0 */
            peep_delete(ip);     /* keeps comments / DEBUGLINE between */
            return;
        }
        if ( ip->length == prev->length &&
            equal_address(ip->oper1, prev->oper2) &&    /* move.l A0,D0 */
            equal_address(ip->oper2, prev->oper1)) {    /* move.l D0,A0 */
            if (ip->oper1->mode == ip->oper2->mode ||
                prev->oper2->mode == am_dreg) {
                peep_delete(ip);     /* keeps comments / DEBUGLINE between */
                return;
            }
        }
        return;
    }

    ep = ip->oper1->offset;

    if (ep == NULL)
        return;

    if (ep->nodetype != en_icon) {
        if (ip->oper2->mode == am_areg) {
            ip->opcode = op_lea;
            ip->length = 0;
            /*
             * move.l #autocon,An -> lea n(Fp),An.  Using am_direct left
             * putconst to print n(A5); am_indx is the real form and avoids
             * a later lea of a stripped amode becoming "lea ,A0".
             */
            if (ep->nodetype == en_autocon) {
                long            off;
                struct ocode   *np;

                off = frame_disp(icon_unpoison(ep->v.i));
                if (d16_ok(off)) {
                    ip->oper1->mode = am_indx;
                    ip->oper1->preg = (enum e_am) frame_areg();
                    ip->oper1->offset = makenode(en_icon, off, NULL);
                }
                else {
                    /*
                     * lea cannot encode >32K displacements.  Rewrite to
                     * move.l Fp,An / adda.l #off,An.
                     */
                    ip->opcode = op_move;
                    ip->length = 4;
                    ip->oper1 = makeareg((enum e_am) frame_areg());
                    np = (struct ocode *) xalloc(sizeof(struct ocode));
                    np->opcode = op_adda;
                    np->length = 4;
                    np->oper1 = make_immed(off);
                    np->oper2 = copy_addr(ip->oper2);
                    np->fwd = ip->fwd;
                    np->back = ip;
                    if (ip->fwd != NULL)
                        ip->fwd->back = np;
                    else
                        peep_tail = np;
                    ip->fwd = np;
                }
            }
            else
                ip->oper1->mode = am_direct;
        }
        if (ip->oper2->mode == am_adec && (int) ip->oper2->preg == 7) {
            ip->opcode = op_pea;
            ip->length = 0;
            ip->oper1->mode = am_direct;
            ip->oper2 = NULL;
        }
        return;
    }
    if (ip->oper2->mode == am_areg) {
        /*
         * move #0,An -> sub.l An,An (2 bytes) instead of move.l #0,An.
         */
        if (ep->v.i == 0) {
            ip->opcode = op_sub;
            ip->length = 4;
            ip->oper1 = ip->oper2;
            ip->oper2 = copy_addr(ip->oper1);
            return;
        }
        if (-32767 < ep->v.i && ep->v.i <= 32767)
            ip->length = 2;
    }
    else if (ip->oper2->mode == am_dreg) {
        /*
         * moveq is a long write.  move.w #0,Dn after swap (wrap-mul
         * mid product) must keep the high word; only long moves fold.
         */
        /*
         * Test the 32-bit value: on a 64-bit host 0xFFFFFFFF is a large
         * positive long, so move.l #-1 missed moveq #-1 (the Amiga-built
         * ac already gets it).
         */
        if (ip->length == 4) {
            unsigned long   u = (unsigned long) ep->v.i & 0xFFFFFFFFUL;

            if (u >= 0xFFFFFF80UL)
                ep->v.i = (long) (u - 0xFFFFFF80UL) - 128L;
        }
        /*
         * move.w/.b #0,Dn -> clr.w/.b Dn: 2 bytes, same flags, the
         * rest of Dn kept.
         */
        if ((ip->length == 1 || ip->length == 2) && ep->v.i == 0) {
            ip->opcode = op_clr;
            ip->oper1 = ip->oper2;
            ip->oper2 = NULL;
            return;
        }
        if (ip->length == 4 && -128 <= ep->v.i && ep->v.i <= 127) {
            ip->opcode = op_moveq;
            ip->length = 0;
            /* moveq already sign-extends Dn: drop an ext of Dn only */
            while (ip->fwd && ip->fwd->opcode == op_ext
                   && ip->fwd->oper1 != NULL
                   && ip->fwd->oper1->mode == am_dreg
                   && ip->fwd->oper1->preg == ip->oper2->preg) {
                ip->fwd = ip->fwd->fwd;
                if (ip->fwd != NULL) {
                    ip->fwd->back = ip;
                }
            }
            /*
             * moveq #n,Dn ; move.l Dn,<ea> -> fold when Dn is scratch.
             * Covers the common moveq #0,D0 / move.l D0,An pattern.
             */
            if (ip->fwd != NULL && ip->fwd->opcode == op_move
                && ip->fwd->length == 4
                && ip->fwd->oper1 != NULL && ip->fwd->oper2 != NULL
                && ip->fwd->oper1->mode == am_dreg
                && ip->fwd->oper1->preg == ip->oper2->preg
                && (int) ip->oper2->preg <= 1
                && !peep_dreg_used_after(ip->fwd, (int) ip->oper2->preg)) {
                if (ip->fwd->oper2->mode == am_areg && ep->v.i == 0) {
                    ip->opcode = op_sub;
                    ip->length = 4;
                    ip->oper1 = ip->fwd->oper2;
                    ip->oper2 = copy_addr(ip->oper1);
                    peep_delete(ip->fwd);
                }
                else if (ip->fwd->oper2->mode == am_dreg) {
                    ip->oper2 = ip->fwd->oper2;
                    peep_delete(ip->fwd);
                }
                else if (ip->fwd->oper2->mode == am_areg) {
                    ip->opcode = op_move;
                    ip->length = 2;
                    ip->oper2 = ip->fwd->oper2;
                    peep_delete(ip->fwd);
                }
            }
        }
    }
    else {
        if (ep->v.i == 0) {
            ip->opcode = op_clr;
            ip->oper1 = ip->oper2;
            ip->oper2 = NULL;
        }
        else if (ip->oper2->mode == am_adec && (int) (ip->oper2)->preg == 7) {
            ip->opcode = op_pea;
            ip->length = 0;
            ip->oper1->mode = am_direct;
            ip->oper2 = NULL;
        }
    }
}

int
equal_address(ap1, ap2)

/*
 * compare two address nodes and return true if they are equivalent.
 */
    struct amode   *ap1, *ap2;
{
    if (ap1 == NULL || ap2 == NULL || ap1->mode != ap2->mode)
        return FALSE;

    switch (ap1->mode) {
    case am_freg:
        return TRUE;
    case am_fpreg:
        return ap1->preg == ap2->preg;
    case am_areg:
    case am_dreg:
    case am_ainc:
    case am_adec:
    case am_ind:
        return ap1->preg == ap2->preg;
    case am_indx:
        return (ap1->preg == ap2->preg) &&
            equalnode(ap1->offset, ap2->offset);
    case am_indx2:
    case am_indx3:
        return (ap1->preg == ap2->preg) &&
            (ap1->sreg == ap2->sreg) && ap1->scale == ap2->scale &&
            equalnode(ap1->offset, ap2->offset);
    }
    return FALSE;
}

void
peep_asl(ip)

/*
 * peephole optimization for add instructions. makes quick immediates out of
 * small constants.
 */
    struct ocode   *ip;
{
    struct enode   *ep;

    if (ip->oper1->mode != am_immed)
        return;

    ep = ip->oper1->offset;

    if (ep->nodetype != en_icon)
        return;

    if (ip->oper2->mode != am_areg && ip->oper2->mode != am_dreg)
        return;

    if (ep->v.i == 1) {
        ip->opcode = op_add;
        ip->oper1 = ip->oper2;
    }
}

void
peep_add(ip)

/*
 * peephole optimization for add instructions. makes quick immediates out of
 * small constants.
 */
    struct ocode   *ip;
{
    struct enode   *ep;

    if (ip->oper1->mode != am_immed)
        return;
    ep = ip->oper1->offset;
    if (ip->oper2->mode != am_areg)
        ip->opcode = op_addi;
    else {
        if (isshort(ep))
            ip->length = 2;
    }
    if (ep->nodetype != en_icon)
        return;
    if (1 <= ep->v.i && ep->v.i <= 8)
        ip->opcode = op_addq;
    else if (-8 <= ep->v.i && ep->v.i <= -1) {
        ip->opcode = op_subq;
        ep->v.i = -ep->v.i;
    }
}

void
peep_sub(ip)

/*
 * peephole optimization for subtract instructions. makes quick immediates
 * out of small constants.
 */
    struct ocode   *ip;
{
    struct enode   *ep;

    if (ip->oper1->mode != am_immed)
        return;
    ep = ip->oper1->offset;
    if (ip->oper2->mode != am_areg)
        ip->opcode = op_subi;
    else {
        if (isshort(ep))
            ip->length = 2;
    }
    if (ep->nodetype != en_icon)
        return;
    if (1 <= ep->v.i && ep->v.i <= 8)
        ip->opcode = op_subq;
    else if (-8 <= ep->v.i && ep->v.i <= -1) {
        ip->opcode = op_addq;
        ep->v.i = -ep->v.i;
    }
}

int
is_comment(op)
    enum e_op       op;
{
    return (op == op_comment || op == op_stabn || op == op_stabs
            || op == op_dline);
}

/* operation size of a flag-setting instruction (moveq is a long) */
static int
peep_len(ip)
    struct ocode   *ip;
{
    return ip->opcode == op_moveq ? 4 : ip->length;
}

/*
 * May tst after prev (which wrote the tested operand) go?  tst clears V
 * and C.  Moves and logic ops clear them too.  Arithmetic and shifts may
 * set them: (y << n) < 0 as asl.l / blt took N^V and was wrong when the
 * shift overflowed.  Then only Z/N branches may follow; blt/bge become
 * bmi/bpl.  Anything else (exg sets no flags at all) keeps the tst.
 */
static int
peep_tst_flags_ok(prev, ip)
    struct ocode   *prev, *ip;
{
    struct ocode   *br;

    switch (prev->opcode) {
    case op_move:
    case op_moveq:
    case op_and:
    case op_andi:
    case op_or:
    case op_ori:
    case op_eor:
    case op_eori:
    case op_not:
    case op_clr:
    case op_ext:
    case op_swap:
        return 1;
    case op_add:
    case op_addi:
    case op_addq:
    case op_sub:
    case op_subi:
    case op_subq:
    case op_neg:
    case op_asl:
    case op_asr:
    case op_lsl:
    case op_lsr:
        break;
    default:
        return 0;
    }
    br = ip->fwd;
    while (br != NULL && is_comment(br->opcode))
        br = br->fwd;
    if (br == NULL)
        return 0;
    switch (br->opcode) {
    case op_beq:
    case op_bne:
    case op_bmi:
    case op_bpl:
        return 1;
    case op_blt:
        br->opcode = op_bmi;
        return 1;
    case op_bge:
        br->opcode = op_bpl;
        return 1;
    }
    return 0;
}

/* is ap data register r? */
static int
peep_is_dreg(ap, r)
    struct amode   *ap;
    int             r;
{
    return ap != NULL && ap->mode == am_dreg && (int) ap->preg == r;
}

/*
 * ext.l Dn when the same ext of Dn appears earlier in the block and
 * nothing since wrote Dn: a short register variable is extended in
 * place before every long read (x, y in Benchwork's backdrop loop).
 * Labels end the search; so does anything that may write Dn.
 */
static void
peep_ext(ip)
    struct ocode   *ip;
{
    struct ocode   *p;
    int             r;

    if (ip->oper1 == NULL || ip->oper1->mode != am_dreg)
        return;
    r = (int) ip->oper1->preg;
    /*
     * Scc Dn / extb.l Dn (or ext.w / ext.l) / neg.l Dn leaves 0 or 1:
     * a further ext.w / ext.l / extb.l of Dn changes nothing.  Earlier
     * deletions here can leave a run of them, so step over those too.
     */
    for (p = ip->back; p != NULL && (p->opcode == op_ext || p->opcode == op_extb)
         && peep_is_dreg(p->oper1, r); p = p->back)
        ;
    if (p != NULL && p->opcode == op_neg && p->length == 4
        && peep_is_dreg(p->oper1, r) && (p = p->back) != NULL
        && (p->opcode == op_extb || (p->opcode == op_ext && p->length == 4))
        && peep_is_dreg(p->oper1, r)) {
        p = p->back;
        if (p != NULL && p->opcode == op_ext && p->length == 2
            && peep_is_dreg(p->oper1, r))
            p = p->back;
        if (p != NULL && p->opcode >= op_scc && p->opcode <= op_svs
            && p->opcode != op_stabn && p->opcode != op_stabs
            && p->opcode != op_dline && p->opcode != op_stop
            && p->opcode != op_sub && p->opcode != op_suba
            && p->opcode != op_subi && p->opcode != op_subq
            && p->opcode != op_subx && peep_is_dreg(p->oper1, r)) {
            peep_delete(ip);
            return;
        }
    }
    for (p = ip->back; p != NULL; p = p->back) {
        switch (p->opcode) {
        case op_comment:
        case op_stabn:
        case op_stabs:
        case op_dline:
            continue;
        case op_ext:
            if (peep_is_dreg(p->oper1, r)) {
                /* only the same ext: ext.w after ext.l extends a byte */
                if (p->length == ip->length)
                    peep_delete(ip);
                return;
            }
            continue;
        case op_cmp:
        case op_cmpa:
        case op_cmpi:
        case op_cmpm:
        case op_tst:
        case op_btst:
        case op_pea:
        case op_lea:
        case op_bcc:
        case op_bcs:
        case op_beq:
        case op_bne:
        case op_bge:
        case op_bgt:
        case op_bhi:
        case op_ble:
        case op_bls:
        case op_blt:
        case op_bmi:
        case op_bpl:
        case op_bvc:
        case op_bvs:
        case op_bra:
            continue;   /* no write to a data register */
        case op_jsr:
        case op_bsr:
            if (r <= 1)
                return;     /* D0/D1 are scratch across calls */
            continue;
        case op_move:
        case op_moveq:
        case op_add:
        case op_addi:
        case op_addq:
        case op_sub:
        case op_subi:
        case op_subq:
        case op_and:
        case op_andi:
        case op_or:
        case op_ori:
        case op_eor:
        case op_eori:
        case op_asl:
        case op_asr:
        case op_lsl:
        case op_lsr:
        case op_muls:
        case op_mulu:
        case op_divs:
        case op_divu:
        case op_neg:
        case op_not:
        case op_clr:
        case op_swap:
        case op_addx:
        case op_subx:
        case op_negx:
            if (p->oper2 != NULL) {
                if (peep_is_dreg(p->oper2, r))
                    return;
            }
            else if (peep_is_dreg(p->oper1, r))
                return;
            continue;
        default:
            return;     /* labels, movem, exg, dbra, divsl, asm ... */
        }
    }
}

void
peep_tst(ip)

/*
 * peephole optimization for test instructions. if previous instruction
 * should have set the condition codes properly delete. return value is true
 * if instruction was deleted.
 */
    struct ocode   *ip;
{
    struct ocode   *prev;

    if (ip->oper1->mode == am_areg) 
        return;

    prev = ip;
    do {
        prev = prev->back;
        if (prev == NULL)
            return;
    } while (is_comment(prev->opcode));

    if ((((prev->opcode == op_move || prev->opcode == op_moveq)
          && equal_address(prev->oper1, ip->oper1))
         && prev->oper2->mode != am_areg
         && peep_len(prev) == ip->length)
        || ((prev->opcode == op_ext) && (prev->length == ip->length)
        && equal_address(prev->oper1, ip->oper1))
        || (prev->opcode != op_label
        && equal_address(prev->oper2, ip->oper1)
        && peep_len(prev) == ip->length
        && peep_tst_flags_ok(prev, ip))) {
        peep_delete(ip);
    }
}

void
peep_cmp(ip)

/*
 * peephole optimization for compare instructions. changes compare #0 to tst
 * and if previous instruction should have set the condition codes properly
 * delete. return value is true if instruction was deleted.
 */
    struct ocode   *ip;
{
    struct enode   *ep;
    int             side;

    if (ip->oper1->mode == am_immed) {
        ep = ip->oper1->offset;
        side = 1;
    }
    else if (ip->oper2->mode == am_immed) {
        ep = ip->oper2->offset;
        side = 2;
    }
    else
        return;

    if (ip->oper2->mode == am_areg || ip->oper1->mode == am_areg) {
        if (isshort(ep))
            ip->length = 2;
        return;
    }

    ip->opcode = op_cmpi;

    if (ep->nodetype != en_icon || ep->v.i != 0)
        return;

    if (side == 1)
        ip->oper1 = ip->oper2;

    ip->oper2 = NULL;
    ip->opcode = op_tst;

    peep_tst(ip);
}

void
peep_muldiv(ip, op)

/*
 * changes multiplies and divides by convienient values to shift operations.
 * op should be either op_asl or op_asr (for divide).
 */
    struct ocode   *ip;
    enum e_op       op;
{
    int             shcnt;

    if (Options.MulDiv32 || ip->oper1->mode != am_immed)
        return;

    if (ip->oper1->offset->nodetype != en_icon)
        return;

    switch (shcnt = (int) (ip->oper1->offset->v.i)) {
    case 2:
        shcnt = 1;
        break;
    case 4:
        shcnt = 2;
        break;
    case 8:
        shcnt = 3;
        break;
    case 16:
        shcnt = 4;
        break;
    case 32:
        shcnt = 5;
        break;
    case 64:
        shcnt = 6;
        break;
    case 128:
        shcnt = 7;
        break;
    case 256:
        shcnt = 8;
        break;
    case 512:
        shcnt = 9;
        break;
    case 1024:
        shcnt = 10;
        break;
    case 2048:
        shcnt = 11;
        break;
    case 4096:
        shcnt = 12;
        break;
    case 8192:
        shcnt = 13;
        break;
    case 16384:
        shcnt = 14;
        break;
    default:
        return;
    }
    ip->oper1->offset->v.i = shcnt;
    ip->opcode = op;
    ip->length = 4;
}

void
peep_uctran(ip)

/*
 * peephole optimization for unconditional transfers. deletes instructions
 * which have no path. applies to bra, jmp, and rts instructions.
 */
    struct ocode   *ip;
{
    while (ip->fwd != NULL && ip->fwd->opcode != op_label) {
        ip->fwd = ip->fwd->fwd;
        if (ip->fwd != NULL)
            ip->fwd->back = ip;
    }

    if (ip->opcode != op_jmp && ip->opcode != op_bra)
        return;

    if (ip->fwd == NULL || ip->fwd->opcode != op_label)
        return;

    if (ip->oper1 == NULL || ip->oper1->mode != am_direct)
        return;

    if (ip->oper1->offset == NULL || ip->oper1->offset->nodetype != en_labcon)
        return;

    if ((int) ip->fwd->oper1 == ip->oper1->offset->v.i) {
        ip->back->fwd = ip->fwd;
        if (ip->fwd != NULL)
            ip->fwd->back = ip->back;
    }
}

static void     peep_dead_clear();
static void     peep_carry();
static void     peep_frame_fwd();
static void     peep_dead_slots();
static void     peep_imm_moveq();
static int      peep_dreg_dead();
extern int      ra_assign();
static void     peep_fold_load();
static void     peep_mask();
static void     peep_postdec();
static void     peep_postinc();
static void     peep_addr_add();
static int      peep_imm32();
static long     of_push_bytes();
static void     peep_bcc_over();

void
opt3()

/*
 * peephole optimizer. This routine calls the instruction specific
 * optimization routines above for each instruction in the peep list.
 */
{
    struct ocode   *ip;

    {
        int             n;

        n = 0;
        for (ip = peep_head; ip != NULL; ip = ip->fwd) {
            if (++n > 100000)
                break;
            /*
             * Immediates as the 32-bit target sees them: on a 64-bit host
             * 0xFFFFFFFF stayed a large positive long and missed every
             * small-constant check (sub.l #-1 for addq.l #1, move.l #-1
             * for moveq), so the Mac build's code differed from the
             * Amiga-built ac's.  Only the bits above 31 change.
             */
            if ((ip->opcode == op_move || ip->opcode == op_add
                 || ip->opcode == op_sub || ip->opcode == op_cmp
                 || ip->opcode == op_and || ip->opcode == op_or
                 || ip->opcode == op_eor)
                && ip->oper1 != NULL && ip->oper1->mode == am_immed
                && ip->oper1->offset != NULL
                && ip->oper1->offset->nodetype == en_icon) {
                unsigned long   u;

                u = (unsigned long) ip->oper1->offset->v.i & 0xFFFFFFFFUL;
                ip->oper1->offset->v.i = (u & 0x80000000UL)
                    ? -(long) (~u & 0xFFFFFFFFUL) - 1L : (long) u;
            }
            switch (ip->opcode) {
            case op_asl:
                peep_asl(ip);
                break;
            case op_move:
                peep_move(ip);
                break;
            case op_add:
                peep_add(ip);
                break;
            case op_sub:
                peep_sub(ip);
                break;
            case op_cmp:
                peep_cmp(ip);
                break;
            case op_tst:
                peep_tst(ip);
                break;
            case op_ext:
                peep_ext(ip);
                break;
            case op_muls:
                peep_muldiv(ip, op_asl);
                break;
            case op_divs:
                /* asr rounds toward -inf; signed divide truncates */
                break;
            case op_mulu:
                peep_muldiv(ip, op_lsl);
                break;
            case op_divu:
                peep_muldiv(ip, op_lsr);
                break;
            case op_bra:
            case op_jmp:
            case op_rts:
                peep_uctran(ip);
            }
        }
    }
    if (func_final_flush)
        flow_opt(0);
    peep_fpu_slots();
    peep_fpu_fp1();
    peep_bcc_over();
    peep_addr_add();
    peep_postdec();
    peep_postinc();
    peep_carry();
    peep_frame_fwd();
    peep_small_folds();
    peep_vt();
    peep_fold_load();
    peep_mask();
    peep_dead_clear();
    peep_dead_slots();
    if (func_final_flush)
        flow_opt(0);
    peep_leaf_rename();
    peep_imm_moveq();
    /*
     * Again: moveq #k,Dn / move.l Dn,M (from move.l #k,M) is a store vt
     * can now follow, so a reload of M right after takes Dn (Proc_1:
     * move.l 12(A3),12(A2) after the store of 5).
     */
    peep_vt();
    peep_xjump();
    peep_bra_next();
    peep_ext_narrow();
    peep_dup_and();
    if (func_final_flush) {
        if (flow_same())
            flow_opt(0);
        (void) flow_keep();
        flow_opt(1);
    }
}

/*
 * and.l #k,Dn that changes nothing:
 *  - Dn already has no bits outside k: an earlier and.l #m,Dn (m within
 *    k), or moveq #0,Dn / move.w|.b x,Dn (0xffff or 0xff within k), seen
 *    through move.l Ds,Dn copies, with nothing writing Dn since in the
 *    block (fillbuf's and.l #255,D3 per shift; wipeout's 65535 after a
 *    zero-extended word);
 *  - only Dn's low byte or word is stored next and Dn dies there
 *    (and.l #65535,D0 / move.b D0,24(A2)).
 */
static int
peep_and_mask(p, k)
    struct ocode   *p;
    unsigned long  *k;
{
    if ((p->opcode != op_and && p->opcode != op_andi) || p->length != 4
        || p->oper1 == NULL || p->oper1->mode != am_immed
        || p->oper1->offset == NULL || p->oper1->offset->nodetype != en_icon
        || p->oper2 == NULL || p->oper2->mode != am_dreg)
        return 0;
    *k = (unsigned long) p->oper1->offset->v.i;
    return 1;
}

static struct ocode *
peep_code_back(p)
    struct ocode   *p;
{
    for (p = p->back; p != NULL && is_comment(p->opcode); p = p->back)
        ;
    return p;
}

static void
peep_dup_and()
{
    struct ocode   *ip, *p, *q, *nx;
    unsigned long   k, m, w;
    int             r, done;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (!peep_and_mask(ip, &k))
            continue;
        r = (int) ip->oper2->preg;
        /* the low byte/word stored next, Dn dead after */
        for (q = ip->fwd; q != NULL && is_comment(q->opcode); q = q->fwd)
            ;
        if (q != NULL && q->opcode == op_move
            && (q->length == 1 || q->length == 2)
            && peep_is_dreg(q->oper1, r) && q->oper2 != NULL
            && !peep_amode_has_dreg(q->oper2, r)
            && ((q->length == 1 ? 0xffUL : 0xffffUL) & ~k) == 0
            && peep_dreg_dead(q, r)) {
            peep_delete(ip);
            continue;
        }
        done = 0;
        for (p = peep_code_back(ip); p != NULL; p = peep_code_back(p)) {
            if (p->opcode == op_label || p->opcode == op_bra
                || p->opcode == op_jmp || p->opcode == op_jsr
                || p->opcode == op_bsr || p->opcode == op_rts
                || p->opcode == op_dc || peep_is_bcc(p->opcode)
                || p->opcode == op_movem || !vt_known(p->opcode))
                break;
            if (!((peep_dwrites(p) >> r) & 1))
                continue;
            if (peep_and_mask(p, &m) && peep_is_dreg(p->oper2, r)) {
                done = (m & ~k) == 0;
                break;
            }
            if (p->opcode == op_move && p->length == 4
                && p->oper1 != NULL && p->oper1->mode == am_dreg
                && peep_is_dreg(p->oper2, r)) {
                r = (int) p->oper1->preg;   /* Dn is a copy of Ds */
                continue;
            }
            if (p->opcode == op_move && (p->length == 1 || p->length == 2)
                && peep_is_dreg(p->oper2, r)
                && !peep_amode_has_dreg(p->oper1, r)
                && (q = peep_code_back(p)) != NULL
                && ((q->opcode == op_moveq && q->oper1 != NULL
                     && q->oper1->offset != NULL
                     && q->oper1->offset->nodetype == en_icon
                     && q->oper1->offset->v.i == 0)
                    || (q->opcode == op_clr && q->length == 4))
                && peep_is_dreg(q->oper2 != NULL && q->opcode == op_moveq
                                ? q->oper2 : q->oper1, r)) {
                w = p->length == 1 ? 0xffUL : 0xffffUL;
                done = (w & ~k) == 0;
                break;
            }
            break;
        }
        if (done && peep_flags_dead(ip))
            peep_delete(ip);
    }
}

/*
 * ext.w / ext.l / extb.l Dn, then move.b (or .w after ext.l alone) of
 * Dn to somewhere else, Dn dead after: the store takes only bytes the
 * extensions left alone, so they go.  move.b (a),D0 / ext.w / ext.l /
 * move.b D0,D3 came from char arguments of inlined calls.
 */
static void
peep_ext_narrow()
{
    struct ocode   *ip, *q, *nx;
    int             r, keep;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if ((ip->opcode != op_ext && ip->opcode != op_extb)
            || ip->oper1 == NULL || ip->oper1->mode != am_dreg)
            continue;
        if (ip->back != NULL && (ip->back->opcode == op_ext
                                 || ip->back->opcode == op_extb)
            && peep_is_dreg(ip->back->oper1, (int) ip->oper1->preg))
            continue;   /* not the first of its run */
        r = (int) ip->oper1->preg;
        keep = 4;
        for (q = ip; q != NULL && (q->opcode == op_ext || q->opcode == op_extb)
             && peep_is_dreg(q->oper1, r); q = q->fwd) {
            if (q->opcode == op_extb || q->length == 2)
                keep = 1;
            else if (keep > 2)
                keep = 2;
        }
        if (q == NULL || q->opcode != op_move || q->length > keep
            || !peep_is_dreg(q->oper1, r) || q->oper2 == NULL
            || peep_is_dreg(q->oper2, r) || !peep_dreg_dead(q, r))
            continue;
        while (ip != q) {
            nx = ip->fwd;
            peep_delete(ip);
            ip = nx;
        }
        nx = q;
    }
}

/*
 * bra L / [labels] / L: the branch falls into its own target.  Passes
 * after peep_uctran (and the return label) leave these behind.
 */
static void
peep_bra_next()
{
    struct ocode   *ip, *q, *nx;
    long            lab;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_bra || ip->back == NULL)
            continue;
        lab = peep_target(ip);
        if (lab < 0)
            continue;
        for (q = ip->fwd; q != NULL && q->opcode == op_label; q = q->fwd)
            if ((long) q->oper1 == lab) {
                ip->back->fwd = ip->fwd;
                ip->fwd->back = ip->back;
                break;
            }
    }
}

/*
 * add/sub/and/or/cmp.l #k,Dn with k in moveq range (not addq/subq):
 * moveq #k,Dt / op.l Dt,Dn when D0 or D1 is free - 4 bytes not 6, and
 * faster.  Flags and X come out the same.
 */
/*
 * Mark which instructions of the peep list lie inside a loop (between a
 * label and a later branch back to it).  Returns a malloc'd array, one
 * entry per list element in order, or NULL.
 */
static char    *
peep_loop_map()
{
    struct ocode   *p;
    long           *labno, lab;
    int            *labidx, nlab, n, i, j, k;
    char           *in;

    n = 0;
    nlab = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        n++;
        if (p->opcode == op_label)
            nlab++;
    }
    in = (char *) malloc((unsigned) n + 1);
    labno = (long *) malloc(sizeof(long) * (unsigned) (nlab + 1));
    labidx = (int *) malloc(sizeof(int) * (unsigned) (nlab + 1));
    if (in == NULL || labno == NULL || labidx == NULL) {
        free(in);
        free((char *) labno);
        free((char *) labidx);
        return NULL;
    }
    memset(in, 0, (unsigned) n + 1);
    k = 0;
    i = 0;
    for (p = peep_head; p != NULL; p = p->fwd, i++)
        if (p->opcode == op_label) {
            labno[k] = (long) p->oper1;
            labidx[k++] = i;
        }
    i = 0;
    for (p = peep_head; p != NULL; p = p->fwd, i++) {
        if (p->opcode != op_bra && !peep_is_bcc(p->opcode)
            && !(p->opcode >= op_dbcc && p->opcode <= op_dbvs))
            continue;
        lab = peep_target(p);
        if (p->opcode >= op_dbcc && p->opcode <= op_dbvs)
            lab = (p->oper2 != NULL && p->oper2->offset != NULL
                   && p->oper2->offset->nodetype == en_labcon)
                ? p->oper2->offset->v.i : -1L;
        if (lab < 0)
            continue;
        for (k = 0; k < nlab; k++)
            if (labno[k] == lab && labidx[k] < i)
                for (j = labidx[k]; j <= i; j++)
                    in[j] = 1;
    }
    free((char *) labno);
    free((char *) labidx);
    return in;
}

static void
peep_imm_moveq()
{
    struct ocode   *ip, *mq;
    struct amode  **pimm, *reg;
    unsigned long   v;
    long            k;
    int             t, idx;
    char           *loops;

    /*
     * 68020+: cmpi/addi/andi.l #k,Dn take no longer than moveq plus the
     * register form, so inside loops keep the immediate (speed first).
     */
    loops = OPT_REF(OPT_OFF_Cpu020) >= 68020 ? peep_loop_map() : NULL;
    idx = -1;
    for (ip = peep_head; ip != NULL; ip = ip->fwd) {
        idx++;
        if (loops != NULL && loops[idx])
            continue;
        if (ip->length != 4 || ip->oper1 == NULL || ip->oper2 == NULL)
            continue;
        if (ip->opcode == op_cmp || ip->opcode == op_cmpi) {
            pimm = &ip->oper2;
            reg = ip->oper1;
        }
        else if (ip->opcode == op_add || ip->opcode == op_sub
                 || ip->opcode == op_and || ip->opcode == op_or
                 || ip->opcode == op_addi || ip->opcode == op_subi
                 || ip->opcode == op_andi || ip->opcode == op_ori) {
            pimm = &ip->oper1;
            reg = ip->oper2;
        }
        else if (ip->opcode == op_move && ip->oper2->mode != am_dreg
                 && ip->oper2->mode != am_areg
                 && !(ip->oper2->mode == am_adec
                      && (int) ip->oper2->preg == 7)) {
            /* move.l #k,mem (8 bytes for d16(An)) -> moveq / move.l Dt */
            pimm = &ip->oper1;
            reg = ip->oper2;
        }
        else
            continue;
        if ((reg->mode != am_dreg && ip->opcode != op_move)
            || !peep_imm32(*pimm, &v))
            continue;
        k = (v & 0x80000000UL) ? -(long) ((~v & 0x7FFFFFFFUL) + 1) : (long) v;
        if (k < -128 || k > 127)
            continue;
        if ((ip->opcode == op_add || ip->opcode == op_sub
             || ip->opcode == op_addi || ip->opcode == op_subi)
            && k >= -8 && k <= 8)
            continue;       /* addq/subq */
        if ((ip->opcode == op_cmpi || ip->opcode == op_move) && k == 0)
            continue;
        for (t = 0; t < 2; t++)
            if (!peep_mentions_d(reg, t) && peep_dreg_dead(ip, t))
                break;
        if (t == 2)
            continue;
        mq = (struct ocode *) xalloc(sizeof(struct ocode));
        mq->opcode = op_moveq;
        mq->length = 4;
        mq->oper1 = make_immed(k);
        mq->oper2 = makedreg((enum e_am) t);
        mq->back = ip->back;
        mq->fwd = ip;
        if (ip->back != NULL)
            ip->back->fwd = mq;
        else
            peep_head = mq;
        ip->back = mq;
        *pimm = makedreg((enum e_am) t);
        if (loops != NULL) {
            /* keep the map in step: mq sits before ip */
            char           *nl;
            int             cnt;
            struct ocode   *q;

            cnt = 0;
            for (q = peep_head; q != NULL; q = q->fwd)
                cnt++;
            nl = (char *) malloc((unsigned) cnt + 1);
            if (nl == NULL) {
                free(loops);
                return;
            }
            memcpy(nl, loops, (unsigned) idx);
            nl[idx] = 0;
            memcpy(nl + idx + 1, loops + idx, (unsigned) (cnt - idx - 1));
            free(loops);
            loops = nl;
            idx++;
        }
        switch (ip->opcode) {
        case op_cmpi: ip->opcode = op_cmp; break;
        case op_addi: ip->opcode = op_add; break;
        case op_subi: ip->opcode = op_sub; break;
        case op_andi: ip->opcode = op_and; break;
        case op_ori: ip->opcode = op_or; break;
        default: break;
        }
    }
    free(loops);
}

/* next / previous instruction, skipping comments and DEBUGLINE */
static struct ocode *
peep_next(ip)
    struct ocode   *ip;
{
    for (ip = ip->fwd; ip != NULL && is_comment(ip->opcode); ip = ip->fwd)
        ;
    return ip;
}

static struct ocode *
peep_prev(ip)
    struct ocode   *ip;
{
    for (ip = ip->back; ip != NULL && is_comment(ip->opcode); ip = ip->back)
        ;
    return ip;
}

static int
peep_is_d(ap, r)
    struct amode   *ap;
    int             r;
{
    return ap != NULL && ap->mode == am_dreg && (int) ap->preg == r;
}

/* any mention of Dr in ap, including D1:D0 pairs and movem masks */
static int
peep_mentions_d(ap, r)
    struct amode   *ap;
    int             r;
{
    if (ap == NULL)
        return 0;
    if (ap->mode == am_pair || ap->mode == am_mask)
        return 1;
    return peep_amode_has_dreg(ap, r);
}

/* bcc/scc/dbcc and the like: they read the condition codes */
static int
peep_reads_cc(op, cv)
    enum e_op       op;
    int             cv;     /* 1: only those reading C or V */
{
    switch (op) {
    case op_beq: case op_bne: case op_bmi: case op_bpl:
    case op_seq: case op_sne: case op_smi: case op_spl:
    case op_dbeq: case op_dbne: case op_dbmi: case op_dbpl:
        return !cv;
    case op_bcc: case op_bcs: case op_bge: case op_bgt: case op_bhi:
    case op_ble: case op_bls: case op_blt: case op_bvc: case op_bvs:
    case op_scc: case op_scs: case op_sge: case op_sgt: case op_shi:
    case op_sle: case op_sls: case op_slt: case op_svc: case op_svs:
    case op_dbcc: case op_dbcs: case op_dbge: case op_dbgt: case op_dbhi:
    case op_dble: case op_dbls: case op_dbvc: case op_dbvs:
    case op_dbra: case op_dbf: case op_dbt:
        return 1;
    default:
        return 0;
    }
}

/* the op_label of an internal label number, or NULL */
static struct ocode *
peep_find_label(lab)
    long            lab;
{
    struct ocode   *p;

    for (p = peep_head; p != NULL; p = p->fwd)
        if (p->opcode == op_label && (long) p->oper1 == lab)
            return p;
    return NULL;
}

/* label number a bra/bcc jumps to, or -1 */
static long
peep_target(ip)
    struct ocode   *ip;
{
    if (ip->oper1 == NULL || ip->oper1->mode != am_direct
        || ip->oper1->offset == NULL
        || ip->oper1->offset->nodetype != en_labcon)
        return -1L;
    return ip->oper1->offset->v.i;
}

static int
peep_is_bcc(op)
    enum e_op       op;
{
    switch (op) {
    case op_bcc: case op_bcs: case op_beq: case op_bge: case op_bgt:
    case op_bhi: case op_ble: case op_bls: case op_blt: case op_bmi:
    case op_bne: case op_bpl: case op_bvc: case op_bvs:
        return 1;
    default:
        /* 68881 FBcc: a conditional branch on the FPU condition codes */
        return is_fpu_bcc(op);
    }
}

/*
 * The function being flushed returns nothing in D0/D1: no return with
 * a value (void is typed as long, so the type cannot tell) and not main,
 * whose end returns 0.
 */
extern int      func_ret_value;

int
peep_void_func()
{
    return !func_ret_value && lastfunc != NULL && lastfunc->name != NULL
        && strcmp(lastfunc->name, "main") != 0;
}

/*
 * True if Dr is certainly overwritten before it is read on every path
 * from p (p itself included).  Follows bra and both ways of a bcc; a
 * label is only a point on the path.  Calls keep D2-D7 but may take
 * D0/D1 as arguments; rts, jmp and inline asm count as reads.  *budget
 * bounds the work.
 */
extern char    *pragma_base_of();
extern int      asm_fn_regs();
extern SYM     *gsearch();

/*
 * May call p read data register r (0 or 1) as an argument?  A plain C
 * function with the stack convention does not; a register-argument
 * function reads D0 for its first integral parameter, D1 for its
 * second; an __asm one its named registers.  #pragma library calls,
 * runtime helpers, LVOs and pointer calls are taken to read both.
 */
static int
peep_call_reads(p, r)
    struct ocode   *p;
    int             r;
{
    struct amode   *ap;
    SYM            *sp, *q;
    char           *nm;
    int             regs[16], n, k, nd, na;

    ap = p->oper1;
    if (ap == NULL || ap->mode != am_direct || ap->offset == NULL
        || ap->offset->nodetype != en_nacon)
        return 1;
    nm = ap->offset->v.sp;
    if (nm == NULL || call_basename(nm) != nm || pragma_base_of(nm) != NULL)
        return 1;
    sp = gsearch(nm);
    if (sp == NULL || sp->tp == NULL || sp->storage_type == sc_library
        || (sp->tp->type != bt_func && sp->tp->type != bt_ifunc))
        return 1;
    n = asm_fn_regs(sp->tp, regs, 16);
    if (n > 0) {
        for (k = 0; k < n; k++)
            if (regs[k] == r)
                return 1;
        return 0;
    }
    if (!fn_uses_regargs(sp))
        return 0;
    nd = 0;
    na = 0;
    for (q = sp->tp->lst.head; q != NULL; q = q->next)
        (void) ra_assign(q->tp, &nd, &na);
    return nd > r;
}

extern int      type_size();

/* does the function return its value (if any) in D0 alone? */
int
peep_ret_d0_only()
{
    TYP            *tp;

    if (lastfunc == NULL || lastfunc->tp == NULL
        || (tp = lastfunc->tp->btp) == NULL)
        return 0;
    switch (tp->type) {
    case bt_char: case bt_uchar: case bt_short: case bt_ushort:
    case bt_long: case bt_unsigned: case bt_ulong: case bt_enum:
    case bt_bool: case bt_pointer: case bt_void:
    case bt_float:      /* a float is returned in D0 alone */
        return type_size(tp) <= 4;
    default:
        return 0;
    }
}

static int
peep_dreg_dead_from(p, r, budget)
    struct ocode   *p;
    int             r;
    int            *budget;
{
    long            lab;

    while (p != NULL) {
        if (--*budget <= 0)
            return 0;
        if (is_comment(p->opcode) || p->opcode == op_label) {
            p = p->fwd;
            continue;
        }
        if (p->opcode == op_bra) {
            if ((lab = peep_target(p)) < 0)
                return 0;
            p = peep_find_label(lab);
            continue;
        }
        if (peep_is_bcc(p->opcode)) {
            if ((lab = peep_target(p)) < 0
                || !peep_dreg_dead_from(peep_find_label(lab), r, budget))
                return 0;
            p = p->fwd;
            continue;
        }
        if (p->opcode == op_rts && r < 2 && peep_void_func())
            return 1;   /* nothing returned in D0/D1 */
        if (p->opcode == op_rts && r == 1 && peep_ret_d0_only())
            return 1;   /* a result of 4 bytes or less is D0 alone */
        switch (p->opcode) {
        case op_rts: case op_rte: case op_rtr: case op_jmp: case op_asm:
        case op_dc:
        case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
        case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
        case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
        case op_dbvs:
            return 0;
        default:
            break;
        }
        if (p->opcode == op_movem && p->oper2 != NULL
            && p->oper2->mode == am_mask && p->oper1 != NULL
            && p->oper1->mode != am_mask) {
            /* movem.l (Ax)+,mask writes, never reads, the mask */
            if ((((long) p->oper2->offset) >> r) & 1)
                return 1;
            p = p->fwd;
            continue;
        }
        if (peep_mentions_d(p->oper1, r))
            return 0;
        if (p->oper2 != NULL && p->oper2->mode != am_dreg
            && peep_mentions_d(p->oper2, r))
            return 0;
        if (p->opcode == op_jsr || p->opcode == op_bsr) {
            if (r < 2)      /* a call clobbers D0/D1 it does not read */
                return !peep_call_reads(p, r);
            p = p->fwd;
            continue;
        }
        if (peep_is_d(p->oper2, r)) {
            if ((p->opcode == op_move && p->length == 4)
                || p->opcode == op_moveq
                || (p->opcode == op_fpmove && p->oper1 != NULL
                    && p->oper1->mode == am_fpreg))
                return 1;   /* fmove.s/.l FPn,Dn writes all 32 bits */
            return 0;       /* read-modify-write, or a partial write */
        }
        if (p->opcode == op_clr && p->length == 4 && peep_is_d(p->oper1, r))
            return 1;
        p = p->fwd;
    }
    return 0;
}

static int
peep_dreg_dead(ip, r)
    struct ocode   *ip;
    int             r;
{
    int             budget = 200;

    return peep_dreg_dead_from(ip->fwd, r, &budget);
}

/*
 * True if no instruction after ip reads C, V or X before they are set
 * again (N and Z are not checked: the callers keep them).
 */
static int
peep_cvx_dead(ip)
    struct ocode   *ip;
{
    struct ocode   *p;
    int             cv, n;

    cv = 1;
    for (p = peep_next(ip), n = 0; p != NULL && n < 64; p = peep_next(p), n++) {
        switch (p->opcode) {
        case op_addx: case op_subx: case op_negx: case op_roxl: case op_roxr:
            return 0;
        case op_jsr: case op_bsr: case op_rts:
            return 1;
        case op_label: case op_bra: case op_jmp: case op_asm: case op_dc:
            return 0;
        case op_add: case op_sub: case op_addq: case op_subq: case op_neg:
        case op_asl: case op_asr: case op_lsl: case op_lsr:
            if (p->oper2 != NULL && p->oper2->mode == am_areg)
                break;      /* adda/suba: no flags */
            if (p->oper2 == NULL && p->oper1 != NULL
                && p->oper1->mode == am_areg)
                break;
            return 1;
        case op_move: case op_moveq: case op_clr: case op_tst: case op_cmp:
        case op_and: case op_or: case op_eor: case op_not: case op_ext:
        case op_extb: case op_swap:
            if (p->opcode == op_move && p->oper2 != NULL
                && p->oper2->mode == am_areg)
                break;
            cv = 0;
            break;
        default:
            if (peep_reads_cc(p->opcode, 1) && cv)
                return 0;
            break;
        }
    }
    return 0;
}

/*
 * Unsigned carry idioms (Mbed TLS bignum MULADDC):
 *
 *   add.l X,Dn / cmp.l X,Dn / scs Dt / ext / neg.l Dt / add.l Dt,Dm
 *     ->  add.l X,Dn / moveq #0,Dt / addx.l Dt,Dm
 *
 * cmp.l X,Dn after add.l X,Dn sets C exactly as the add did; moveq keeps
 * X, sets Z, and addx then leaves every flag as add.l Dt,Dm would.  X
 * may also be a register just loaded from the cmp operand.  And:
 *
 *   neg.l Dt / add.l Dt,Dm  ->  sub.l Dt,Dm   (and neg / sub -> add)
 *
 * when Dt is dead and nothing reads C, V or X before they are set again.
 */
static void
peep_carry()
{
    struct ocode   *ip, *nx, *cmp, *add, *ld, *p, *neg, *use;
    int             t, n;

    n = 0;
    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (++n > 200000)
            break;
        if (ip->opcode == op_neg && ip->length == 4
            && ip->oper1 != NULL && ip->oper1->mode == am_dreg) {
            t = (int) ip->oper1->preg;
            use = peep_next(ip);
            if (use != NULL && (use->opcode == op_add || use->opcode == op_sub)
                && use->length == 4 && peep_is_d(use->oper1, t)
                && use->oper2 != NULL && use->oper2->mode == am_dreg
                && !peep_is_d(use->oper2, t)
                && peep_dreg_dead(use, t) && peep_cvx_dead(use)) {
                use->opcode = use->opcode == op_add ? op_sub : op_add;
                peep_delete(ip);
            }
            continue;
        }
        if (ip->opcode != op_scs || ip->oper1 == NULL
            || ip->oper1->mode != am_dreg)
            continue;
        t = (int) ip->oper1->preg;
        cmp = peep_prev(ip);
        /* AC keeps cmp.l Y,Dn as oper1 = Dn, oper2 = Y (OutCode swaps) */
        if (cmp == NULL || cmp->opcode != op_cmp || cmp->length != 4
            || cmp->oper1 == NULL || cmp->oper1->mode != am_dreg
            || cmp->oper2 == NULL)
            continue;
        add = peep_prev(cmp);
        if (add == NULL || add->opcode != op_add || add->length != 4
            || !equal_address(add->oper2, cmp->oper1))
            continue;
        /* the cmp operand must be the add operand, side-effect free */
        if (cmp->oper2->mode == am_ainc || cmp->oper2->mode == am_adec
            || cmp->oper2->mode == am_immed
            || peep_mentions_d(cmp->oper2, (int) cmp->oper1->preg))
            continue;
        if (!equal_address(add->oper1, cmp->oper2)) {
            ld = peep_prev(add);
            if (ld == NULL || ld->opcode != op_move || ld->length != 4
                || add->oper1 == NULL || add->oper1->mode != am_dreg
                || !equal_address(ld->oper2, add->oper1)
                || !equal_address(ld->oper1, cmp->oper2))
                continue;
        }
        /* Dt is written after the add (moveq), so only Dn must differ */
        if (peep_is_d(cmp->oper1, t))
            continue;
        /* scs Dt / extb.l Dt | ext.w Dt, ext.l Dt / neg.l Dt / add.l Dt,Dm */
        p = peep_next(ip);
        if (p != NULL && p->opcode == op_extb && peep_is_d(p->oper1, t))
            p = peep_next(p);
        else if (p != NULL && p->opcode == op_ext && p->length == 2
                 && peep_is_d(p->oper1, t)
                 && (p = peep_next(p)) != NULL && p->opcode == op_ext
                 && p->length == 4 && peep_is_d(p->oper1, t))
            p = peep_next(p);
        else
            continue;
        neg = NULL;
        if (p != NULL && p->opcode == op_neg && p->length == 4
            && peep_is_d(p->oper1, t)) {
            neg = p;
            use = peep_next(p);
            if (use == NULL || use->opcode != op_add)
                continue;
        }
        else {
            use = p;        /* neg / add already folded to sub */
            if (use == NULL || use->opcode != op_sub)
                continue;
        }
        if (use->length != 4 || !peep_is_d(use->oper1, t)
            || use->oper2 == NULL || use->oper2->mode != am_dreg
            || peep_is_d(use->oper2, t) || !peep_dreg_dead(use, t))
            continue;
        /* cmp -> moveq #0,Dt; scs -> addx.l Dt,Dm; the rest goes */
        cmp->opcode = op_moveq;
        cmp->length = 0;
        cmp->oper1 = make_immed(0L);
        cmp->oper2 = copy_addr(ip->oper1);
        ip->opcode = op_addx;
        ip->length = 4;
        ip->oper2 = copy_addr(use->oper2);
        for (p = peep_next(ip); p != use; p = nx) {
            nx = peep_next(p);
            peep_delete(p);
        }
        nx = use->fwd;
        peep_delete(use);
        (void) neg;
    }
}

/* a d(A5) frame slot with a constant displacement */
static int
peep_frame_slot(ap, off)
    struct amode   *ap;
    long           *off;
{
    if (ap == NULL || ap->mode != am_indx || (int) ap->preg != frame_areg()
        || ap->offset == NULL || ap->offset->nodetype != en_icon)
        return 0;
    *off = ap->offset->v.i;
    return 1;
}

/* operand size in bytes of ip (moveq/scc/etc. treated as 4) */
static int
peep_bytes(ip)
    struct ocode   *ip;
{
    /* an FPU .d (or .x) access is 8 bytes; .s / .l are 4 */
    if (is_fpu_op(ip->opcode) && ip->length >= FP_D)
        return 8;
    return (ip->length == 1 || ip->length == 2) ? ip->length : 4;
}

/*
 * Lowest frame displacement whose address escapes (lea/pea of a slot,
 * indexed or computed frame operands, inline asm): any slot that reaches
 * it may be read or written through a pointer.  0x7fffffff: none.
 */
static long
peep_frame_escape()
{
    struct ocode   *p;
    struct amode   *ap;
    long            esc, off;
    int             k;

    esc = 0x7fffffffL;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode))
            continue;
        if (p->opcode == op_asm)
            return -0x7fffffffL;
        if (p->opcode == op_link || p->opcode == op_unlk)
            continue;
        for (k = 0; k < 2; k++) {
            ap = k ? p->oper2 : p->oper1;
            if (ap == NULL)
                continue;
            /* &local: an immediate autocon, written as d(A5) */
            if ((ap->mode == am_immed || ap->mode == am_direct)
                && ap->offset != NULL) {
                if (ap->offset->nodetype == en_autocon) {
                    if (ap->offset->v.i < esc)
                        esc = ap->offset->v.i;
                }
                else if (ap->offset->nodetype != en_icon
                         && ap->offset->nodetype != en_labcon
                         && ap->offset->nodetype != en_nacon
                         && ap->offset->nodetype != en_intrlab)
                    return -0x7fffffffL;    /* sums: autocon + k ... */
                continue;
            }
            if (ap->mode == am_mask || ap->mode == am_pair
                || ap->mode == am_dreg || ap->mode == am_immed
                || ap->mode == am_direct)
                continue;
            if ((int) ap->preg != frame_areg() && !((ap->mode == am_indx2
                    || ap->mode == am_indx3) && (int) ap->sreg == frame_areg()
                    && ap->mode == am_indx3))
                continue;
            if (peep_frame_slot(ap, &off)) {
                if ((p->opcode == op_lea || p->opcode == op_pea) && off < esc)
                    esc = off;
                continue;
            }
            return -0x7fffffffL;    /* A5 itself, (A5), (A5,Dn) ... */
        }
    }
    return esc;
}

/* writes ip to memory other than the stack top? */
static int
peep_writes_mem(ip)
    struct ocode   *ip;
{
    struct amode   *ap;

    switch (ip->opcode) {
    case op_cmp: case op_cmpa: case op_cmpi: case op_cmpm: case op_tst:
    case op_btst: case op_pea: case op_lea: case op_link: case op_unlk:
        return 0;
    default:
        break;
    }
    ap = ip->oper2 != NULL ? ip->oper2 : ip->oper1;
    if (ap == NULL)
        return 0;
    switch (ap->mode) {
    case am_dreg: case am_areg: case am_immed: case am_freg: case am_pair:
    case am_mask: case am_fpreg:
        return 0;
    case am_adec:
        return (int) ap->preg != 7;     /* pushes go below the frame */
    default:
        return 1;
    }
}

/* data registers ip may write, as a mask */
static int
peep_dwrites(ip)
    struct ocode   *ip;
{
    struct amode   *ap;
    int             m;

    m = 0;
    if (ip->opcode == op_exg) {
        if (ip->oper1 != NULL && ip->oper1->mode == am_dreg)
            m |= 1 << (int) ip->oper1->preg;
    }
    ap = ip->oper2;
    if (ap == NULL) {
        ap = ip->oper1;
        if (ip->opcode == op_tst || ip->opcode == op_pea
            || ip->opcode == op_jmp)
            ap = NULL;
    }
    else if (ip->opcode == op_cmp || ip->opcode == op_cmpa
             || ip->opcode == op_btst)
        ap = NULL;
    if (ap != NULL) {
        if (ap->mode == am_dreg)
            m |= 1 << (int) ap->preg;
        else if (ap->mode == am_pair)
            m |= (1 << (int) ap->preg) | (1 << (int) ap->sreg);
        else if (ap->mode == am_mask)
            m = 0xff;
    }
    return m;
}

/* nothing after ip reads N, Z, V or C before they are all set again */
static int
peep_flags_dead(ip)
    struct ocode   *ip;
{
    struct ocode   *p;
    int             n;

    for (p = peep_next(ip), n = 0; p != NULL && n < 32; p = peep_next(p), n++) {
        if (peep_reads_cc(p->opcode, 0) || peep_reads_cc(p->opcode, 1))
            return 0;
        switch (p->opcode) {
        case op_label:
            break;      /* no reader: the path goes on through it */
        case op_addx: case op_subx: case op_negx: case op_roxl: case op_roxr:
        case op_bra: case op_jmp: case op_asm: case op_dc:
            return 0;
        case op_jsr: case op_bsr: case op_rts:
            return 1;
        case op_cmpi: case op_cmpa: case op_addi: case op_subi: case op_andi:
        case op_ori: case op_eori:
            return 1;
        case op_move: case op_moveq: case op_clr: case op_tst: case op_cmp:
        case op_and: case op_or: case op_eor: case op_not: case op_ext:
        case op_extb: case op_add: case op_sub: case op_addq: case op_subq:
        case op_neg: case op_asl: case op_asr: case op_lsl: case op_lsr:
        case op_swap:
            if ((p->oper2 != NULL && p->oper2->mode == am_areg)
                || (p->oper2 == NULL && p->oper1 != NULL
                    && p->oper1->mode == am_areg))
                break;      /* movea / adda: flags untouched */
            return 1;
        default:
            break;
        }
    }
    return 0;
}

/*
 * Frame slots: move.l Dx,d(A5) ... move.l d(A5),Dy  ->  move.l Dx,Dy
 * when nothing in between (straight-line) changes Dx or the slot; then
 * drop stores to slots nothing reads (r = (u64)a * b whose halves were
 * only read back, Mbed TLS MULADDC).
 */
/* 0-7 for Dn, 8-15 for An, else -1 */
static int
peep_reg_id(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return -1;
    if (ap->mode == am_dreg)
        return (int) ap->preg;
    if (ap->mode == am_areg)
        return 8 + (int) ap->preg;
    return -1;
}

/* address registers (bit n = An) ip may change */
static int
peep_awrites(ip)
    struct ocode   *ip;
{
    struct amode   *ap;
    int             m, k;

    m = 0;
    if (ip->opcode == op_exg && ip->oper1 != NULL
        && ip->oper1->mode == am_areg)
        m |= 1 << (int) ip->oper1->preg;
    for (k = 0; k < 2; k++) {
        ap = k ? ip->oper2 : ip->oper1;
        if (ap != NULL && (ap->mode == am_ainc || ap->mode == am_adec))
            m |= 1 << (int) ap->preg;
    }
    ap = ip->oper2;
    if (ap == NULL) {
        ap = ip->oper1;
        if (ip->opcode == op_tst || ip->opcode == op_pea
            || ip->opcode == op_jmp)
            ap = NULL;
    }
    else if (ip->opcode == op_cmp || ip->opcode == op_cmpa
             || ip->opcode == op_btst)
        ap = NULL;
    if (ap != NULL) {
        if (ap->mode == am_areg)
            m |= 1 << (int) ap->preg;
        else if (ap->mode == am_mask)
            m |= (int) ((((long) ap->offset) >> 8) & 0xff);
        else if (ap->mode == am_pair)
            m = 0xff;
    }
    return m;
}

/*
 * Can ip read its frame-slot source (oper1) from a register instead?
 * move.l to anywhere; add/sub/and/or.l into a register.
 */
static int
peep_fwd_user(ip)
    struct ocode   *ip;
{
    if (ip->length != 4 || ip->oper1 == NULL || ip->oper2 == NULL)
        return 0;
    if (ip->opcode == op_move)
        return 1;
    if (ip->opcode == op_add || ip->opcode == op_sub
        || ip->opcode == op_and || ip->opcode == op_or)
        return peep_reg_id(ip->oper2) >= 0;
    return 0;
}

/* ip reads reg in place of its frame slot (or goes, if a no-op) */
static void
peep_fwd_use(ip, p, reg, pdel)
    struct ocode   *ip;
    struct ocode   *p;
    struct amode   *reg;
    struct ocode  **pdel;
{
    if (reg->mode == am_areg && ip->opcode != op_move
        && ip->opcode != op_add && ip->opcode != op_sub)
        return;                 /* and/or take no An source */
    if (ip->opcode == op_move && equal_address(reg, ip->oper2)) {
        if (ip->oper2->mode == am_areg || p == peep_prev(ip)
            || peep_flags_dead(ip))
            *pdel = ip;         /* same value already there */
        return;
    }
    ip->oper1 = copy_addr(reg);
}


/*
 * From p on, are bits 8-31 of Dr never read before Dr is wholly written
 * or dead?  Byte-sized operations on Dr itself are allowed.
 */
static int
peep_bytes_only_from(p, r, budget)
    struct ocode   *p;
    int             r;
    int            *budget;
{
    long            lab;
    int             k, w;
    struct amode   *ap;

    while (p != NULL) {
        if (--*budget <= 0)
            return 0;
        if (is_comment(p->opcode) || p->opcode == op_label) {
            p = p->fwd;
            continue;
        }
        if (p->opcode == op_bra) {
            if ((lab = peep_target(p)) < 0)
                return 0;
            p = peep_find_label(lab);
            continue;
        }
        if (peep_is_bcc(p->opcode)) {
            if ((lab = peep_target(p)) < 0
                || !peep_bytes_only_from(peep_find_label(lab), r, budget))
                return 0;
            p = p->fwd;
            continue;
        }
        switch (p->opcode) {
        case op_rts: case op_rte: case op_rtr: case op_jmp: case op_asm:
        case op_dc: case op_movem:
        case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
        case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
        case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
        case op_dbvs:
            return peep_dreg_dead_from(p, r, budget);
        case op_jsr: case op_bsr:
            if (peep_mentions_d(p->oper1, r))
                return 0;
            if (r < 2)
                return !peep_call_reads(p, r);
            p = p->fwd;
            continue;
        default:
            break;
        }
        w = 0;      /* Dr as a plain operand of a byte operation */
        for (k = 0; k < 2; k++) {
            ap = k ? p->oper2 : p->oper1;
            if (ap == NULL || !peep_mentions_d(ap, r))
                continue;
            if (!peep_is_d(ap, r))
                return 0;       /* an index, a pair, a mask */
            w = 1;
        }
        if (!w) {
            p = p->fwd;
            continue;
        }
        if (p->length == 1 && p->opcode != op_ext && p->opcode != op_extb
            && p->opcode != op_swap && p->opcode != op_asr
            && p->opcode != op_lsr && p->opcode != op_ror
            && p->opcode != op_rol && p->opcode != op_divs
            && p->opcode != op_divu) {
            p = p->fwd;
            continue;
        }
        /* written whole without being read */
        if (((p->opcode == op_move && p->length == 4)
             || p->opcode == op_moveq)
            && peep_is_d(p->oper2, r) && !peep_mentions_d(p->oper1, r))
            return 1;
        if (p->opcode == op_clr && p->length == 4 && peep_is_d(p->oper1, r))
            return 1;
        return 0;
    }
    return 0;
}

/*
 * Small folds:
 *   move.l #k,Dn / neg.l Dn                   ->  move.l #-k,Dn
 *   moveq #0,Dn / move.b x,Dn   (only bytes of Dn read)  ->  move.b x,Dn
 *   ext Dn      (Dn dead, flags dead)          ->  (gone)
 */
static void
peep_small_folds()
{
    struct ocode   *ip, *nx, *p;
    unsigned long   u;
    long            k;
    int             r, budget;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode == op_move && ip->length == 4
            && ip->oper2 != NULL && ip->oper2->mode == am_dreg
            && peep_imm32(ip->oper1, &u)
            && (p = peep_next(ip)) != NULL && p->opcode == op_neg
            && p->length == 4 && peep_is_d(p->oper1, (int) ip->oper2->preg)
            && peep_cvx_dead(p)) {
            u = (0UL - u) & 0xFFFFFFFFUL;
            k = (u & 0x80000000UL) ? -(long) (~u & 0xFFFFFFFFUL) - 1L
                : (long) u;
            ip->oper1 = make_immed(k);
            if (k >= -128L && k <= 127L)
                ip->opcode = op_moveq;
            nx = p->fwd;
            peep_delete(p);
            continue;
        }
        if (ip->opcode == op_moveq && ip->oper2 != NULL
            && ip->oper2->mode == am_dreg && peep_imm32(ip->oper1, &u)
            && u == 0 && (p = peep_next(ip)) != NULL
            && p->opcode == op_move && p->length == 1
            && peep_is_d(p->oper2, r = (int) ip->oper2->preg)
            && !peep_mentions_d(p->oper1, r)) {
            budget = 200;
            if (peep_bytes_only_from(p->fwd, r, &budget))
                peep_delete(ip);
            continue;
        }
        if ((ip->opcode == op_ext || ip->opcode == op_extb)
            && ip->oper1 != NULL && ip->oper1->mode == am_dreg
            && peep_dreg_dead(ip, (int) ip->oper1->preg)
            && peep_flags_dead(ip)) {
            peep_delete(ip);
            continue;
        }
    }
}


/* registers (bit 0-7 Dn, 8-15 An) an operand names */
static long
lr_regs(ap)
    struct amode   *ap;
{
    long            m;

    if (ap == NULL)
        return 0;
    m = 0;
    switch (ap->mode) {
    case am_dreg:
        m = 1L << (int) ap->preg;
        break;
    case am_areg: case am_ind: case am_ainc: case am_adec: case am_indx:
        if ((int) ap->preg < 8)
            m = 1L << (8 + (int) ap->preg);
        break;
    case am_indx2:
        if ((int) ap->preg < 8)
            m = 1L << (8 + (int) ap->preg);
        m |= 1L << (int) ap->sreg;
        break;
    case am_indx3:
        m = (1L << (8 + (int) ap->preg)) | (1L << (8 + (int) ap->sreg));
        break;
    case am_pair:
        m = (1L << (int) ap->preg) | (1L << (int) ap->sreg);
        break;
    case am_mask:
        m = (long) ap->offset & 0xFFFFL;
        break;
    default:
        break;
    }
    return m;
}

/* register id from (to) in a copy of ap */
static struct amode *
lr_rename_ap(ap, from, to)
    struct amode   *ap;
    int             from, to;
{
    struct amode   *np;

    if (ap == NULL || !((lr_regs(ap) >> from) & 1) || ap->mode == am_mask)
        return ap;
    np = copy_addr(ap);
    if (from < 8) {
        if ((ap->mode == am_dreg || ap->mode == am_pair)
            && (int) ap->preg == from)
            np->preg = (enum e_am) to;
        if ((ap->mode == am_indx2 || ap->mode == am_pair)
            && (int) ap->sreg == from)
            np->sreg = (enum e_am) to;
    }
    else {
        if (ap->mode != am_dreg && ap->mode != am_pair
            && (int) ap->preg == from - 8)
            np->preg = (enum e_am) (to - 8);
        if (ap->mode == am_indx3 && (int) ap->sreg == from - 8)
            np->sreg = (enum e_am) (to - 8);
    }
    return np;
}

/* restore of the saved registers before the return: movem (A7)+,mask */
static int
lr_is_restore(p)
    struct ocode   *p;
{
    struct ocode   *q;

    if (p->opcode != op_movem || p->oper1 == NULL || p->oper2 == NULL
        || p->oper1->mode != am_ainc || (int) p->oper1->preg != 7
        || p->oper2->mode != am_mask
        || ((long) p->oper2->offset & 0xFFFFL) != (long) save_mask)
        return 0;
    q = peep_next(p);
    if (q != NULL && (q->opcode == op_unlk || q->opcode == op_link))
        q = peep_next(q);
    return q != NULL && q->opcode == op_rts;
}

/*
 * A function that calls nothing keeps D0/D1/A0/A1 to itself: a saved
 * register it holds a variable in becomes one of those it never names
 * (SAS/C Http_cc_merge works in A0/A1 with no save).  A register
 * parameter copied to a saved register at entry stays where it came.
 */
static void
peep_leaf_rename()
{
    struct ocode   *p, *save, *nx, *pmove[16];
    long            used, mask;
    int             from, to, n, k, pre;

    if (save_mask == 0 || lastfunc == NULL || lastfunc->tp == NULL
        || (lastfunc->tp->qualifiers & QUAL_INTERRUPT))
        return;
    save = NULL;
    used = 0;
    pre = 1;
    for (k = 0; k < 16; k++)
        pmove[k] = NULL;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (is_comment(p->opcode))
            continue;
        switch (p->opcode) {
        case op_jsr: case op_bsr: case op_asm: case op_trap: case op_rte:
        case op_rtr: case op_stop: case op_reset:
            return;
        case op_label: case op_dc:
            pre = 0;
            continue;
        default:
            break;
        }
        if (save == NULL && p->opcode == op_movem && p->oper2 != NULL
            && p->oper2->mode == am_adec && (int) p->oper2->preg == 7
            && p->oper1 != NULL && p->oper1->mode == am_mask
            && ((long) p->oper1->offset & 0xFFFFL) == (long) save_mask) {
            save = p;
            continue;
        }
        if (lr_is_restore(p))
            continue;
        if (peep_is_bcc(p->opcode) || p->opcode == op_bra
            || p->opcode == op_jmp)
            pre = 0;
        /* entry copy of a scratch register: move.l Rs,Rv */
        if (pre && save != NULL && p->opcode == op_move && p->length == 4
            && ((k = peep_reg_id(p->oper1)) == 0 || k == 1 || k == 8
                || k == 9) && peep_reg_id(p->oper2) >= 0
            && ((save_mask >> peep_reg_id(p->oper2)) & 1)
            && pmove[k] == NULL && !((used >> k) & 1)) {
            pmove[k] = p;
            used |= lr_regs(p->oper2);
            continue;
        }
        used |= lr_regs(p->oper1) | lr_regs(p->oper2);
    }
    if (save == NULL)
        return;
    mask = save_mask;
    for (from = 0; from < 15; from++) {
        /* not A4 as the data base, nor A5 unless frame_pseudo freed it */
        if (!((mask >> from) & 1)
            || (from == 12 && OPT_REF(OPT_OFF_DataNear))
            || (from == 13 && !frame_pseudo))
            continue;
        to = -1;
        /* the scratch register its parameter arrived in */
        for (k = 0; k < 16; k++)
            if (pmove[k] != NULL && !((used >> k) & 1)
                && peep_reg_id(pmove[k]->oper2) == from
                && (k < 8) == (from < 8))
                to = k;
        /*
         * Do not invent a scratch home for an argument that arrived in
         * `from` and stayed there.  Renaming A6->A0 with no entry
         * move.l A6,A0 makes the body read A0 while the caller left the
         * value in A6 (AmiTLS OpenLib / __asm library vectors).
         */
        if (to < 0 && (fn_param_mask(lastfunc) & (1L << from)) != 0)
            continue;
        for (k = from < 8 ? 0 : 8; to < 0 && k < (from < 8 ? 2 : 10); k++)
            if (!((used >> k) & 1) && pmove[k] == NULL)
                to = k;
        if (to < 0)
            continue;
        for (p = peep_head; p != NULL; p = nx) {
            nx = p->fwd;
            if (p == save || p->opcode == op_label || is_comment(p->opcode)
                || lr_is_restore(p))
                continue;
            if (p == pmove[to]) {
                /*
                 * move.l Rs,Rs: nothing, unless a branch follows on the
                 * flags it set (its tst went as redundant).
                 */
                if (to < 8 && !peep_flags_dead(p)) {
                    p->opcode = op_tst;
                    p->oper1 = lr_rename_ap(p->oper2, from, to);
                    p->oper2 = NULL;
                }
                else
                    peep_delete(p);
                pmove[to] = NULL;
                continue;
            }
            p->oper1 = lr_rename_ap(p->oper1, from, to);
            p->oper2 = lr_rename_ap(p->oper2, from, to);
        }
        used |= 1L << to;
        mask &= ~(1L << from);
    }
    if (mask == save_mask)
        return;
    n = 0;
    for (p = peep_head; p != NULL; p = nx) {
        nx = p->fwd;
        if (p == save || lr_is_restore(p)) {
            if (mask == 0) {
                peep_delete(p);
                continue;
            }
            if (p == save)
                p->oper1 = make_mask(mask);
            else
                p->oper2 = make_mask(mask);
            ++n;
        }
    }
    save_mask = (int) mask;
}

/* operands that print the same */
static int
xj_amode_eq(a, b)
    struct amode   *a, *b;
{
    if (a == NULL || b == NULL)
        return a == b;
    if (a->mode != b->mode || a->preg != b->preg)
        return 0;
    switch (a->mode) {
    case am_dreg: case am_areg: case am_ind: case am_ainc: case am_adec:
    case am_freg: case am_fpreg:
        return 1;
    case am_mask:
        return a->offset == b->offset;
    case am_pair:
        return a->sreg == b->sreg;
    case am_indx2: case am_indx3:
        if (a->sreg != b->sreg || a->scale != b->scale)
            return 0;
        return vt_node_eq(a->offset, b->offset);
    case am_indx: case am_direct: case am_immed: case am_xpc:
        return vt_node_eq(a->offset, b->offset);
    default:
        return 0;
    }
}

static int
xj_insn_eq(p, q)
    struct ocode   *p, *q;
{
    return p->opcode == q->opcode && p->length == q->length
        && xj_amode_eq(p->oper1, q->oper1) && xj_amode_eq(p->oper2, q->oper2);
}

/* an instruction a tail may include (no label, branch, table or asm) */
static int
xj_plain(p)
    struct ocode   *p;
{
    if (p == NULL)
        return 0;
    switch (p->opcode) {
    case op_label: case op_dc: case op_asm: case op_bra: case op_jmp:
    case op_rts: case op_rte: case op_rtr: case op_link: case op_unlk:
    case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
    case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
    case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
    case op_dbvs: case op_stabn: case op_stabs:
        return 0;
    default:
        return !peep_is_bcc(p->opcode);
    }
}

static int
xj_node_lab(ep, lab)
    struct enode   *ep;
    long            lab;
{
    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_labcon:
        return ep->v.i == lab;
    case en_add: case en_sub:
        return xj_node_lab(ep->v.p[0], lab) || xj_node_lab(ep->v.p[1], lab);
    default:
        return 0;
    }
}

static int
xj_ap_lab(ap, lab)
    struct amode   *ap;
    long            lab;
{
    if (ap == NULL || ap->mode == am_mask || ap->mode == am_dreg
        || ap->mode == am_areg)
        return 0;
    return xj_node_lab(ap->offset, lab);
}

/*
 * bra/bcc L where L: bra M  ->  bra/bcc M; then labels nothing names go
 * (so the tails before them can merge further).
 */
static void
xj_thread()
{
    struct ocode   *p, *q, *nx;
    long            lab, m;
    int             n;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode != op_bra && !peep_is_bcc(p->opcode))
            continue;
        for (n = 0; n < 8 && (lab = peep_target(p)) >= 0; n++) {
            q = peep_find_label(lab);
            while (q != NULL && (q->opcode == op_label || is_comment(q->opcode)))
                q = q->fwd;
            if (q == NULL || q->opcode != op_bra || (m = peep_target(q)) < 0
                || m == lab || q == p)
                break;
            p->oper1 = make_label(m);
        }
    }
    /* jump table entries DC.w L-T where L: bra M  ->  DC.w M-T */
    for (p = peep_head; p != NULL; p = p->fwd) {
        struct enode   *d;

        if (p->opcode != op_dc || p->oper1 == NULL
            || (d = p->oper1->offset) == NULL || d->nodetype != en_sub
            || d->v.p[0] == NULL || d->v.p[0]->nodetype != en_labcon)
            continue;
        for (n = 0; n < 8; n++) {
            lab = d->v.p[0]->v.i;
            q = peep_find_label(lab);
            while (q != NULL && (q->opcode == op_label || is_comment(q->opcode)))
                q = q->fwd;
            if (q == NULL || q->opcode != op_bra || (m = peep_target(q)) < 0
                || m == lab)
                break;
            d->v.p[0] = makenode(en_labcon, m, NULL);
        }
    }
    for (p = peep_head; p != NULL; p = nx) {
        nx = p->fwd;
        if (p->opcode != op_label)
            continue;
        lab = (long) p->oper1;
        for (q = peep_head; q != NULL; q = q->fwd)
            if (q->opcode != op_label && !is_comment(q->opcode)
                && (xj_ap_lab(q->oper1, lab) || xj_ap_lab(q->oper2, lab)))
                break;
        if (q == NULL)
            peep_delete(p);
    }
    /* code after bra/jmp/rts that no label reaches now */
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode != op_bra && p->opcode != op_jmp && p->opcode != op_rts)
            continue;
        while ((q = p->fwd) != NULL && q->opcode != op_label
               && q->opcode != op_dc && q->opcode != op_asm)
            peep_delete(q);
        /* jmp tab(PC,..) / tab: / DC.w ...: nothing falls out of the table */
        if (p->opcode == op_jmp && (q = p->fwd) != NULL
            && q->opcode == op_label && q->fwd != NULL
            && q->fwd->opcode == op_dc) {
            for (q = q->fwd; q->fwd != NULL && q->fwd->opcode == op_dc;
                 q = q->fwd)
                ;
            while (q->fwd != NULL && q->fwd->opcode != op_label
                   && q->fwd->opcode != op_dc && q->fwd->opcode != op_asm)
                peep_delete(q->fwd);
        }
    }
}

/*
 * Cross-jumping (tail merging), as SAS/C does for error exits:
 *
 *   pea 8713 / bsr _err / addq.w #4,A7 / moveq #0,D0 / bra L37
 *   ...
 *   pea 8713 / bsr _err / addq.w #4,A7 / moveq #0,D0 / bra L37
 *
 * The second copy becomes a bra to the first.  Both paths reach L37 at
 * the same stack depth after the same instructions, so they start at
 * the same depth too.  A copy that falls into L37 serves as well.
 */
static void
peep_xjump()
{
    struct ocode   *b2, *b1, *p1, *p2, *best, *bstart, *lp, *nx;
    long            lab;
    int             k, bestk, changed, rounds;

    if (Options.Debug)
        return;
    for (rounds = 0; rounds < 4; rounds++) {
        changed = 0;
        xj_thread();
        for (b2 = peep_head; b2 != NULL; b2 = b2->fwd) {
            if (b2->opcode != op_bra || (lab = peep_target(b2)) < 0)
                continue;
            if (!xj_plain(peep_prev(b2)))
                continue;
            best = NULL;
            bstart = NULL;
            bestk = 0;
            for (b1 = peep_head; b1 != NULL; b1 = b1->fwd) {
                /* another way into lab: a bra, or falling into the label */
                if (b1 == b2)
                    continue;
                if (b1->opcode == op_bra && peep_target(b1) == lab)
                    p1 = peep_prev(b1);
                else if (b1->opcode == op_label && (long) b1->oper1 == lab
                         && (p1 = peep_prev(b1)) != NULL && xj_plain(p1))
                    ;
                else
                    continue;
                k = 0;
                for (p2 = peep_prev(b2); xj_plain(p1) && xj_plain(p2)
                     && p1 != p2 && p1 != b2 && p2 != b1
                     && xj_insn_eq(p1, p2) && k < 64; k++) {
                    lp = p1;
                    p1 = peep_prev(p1);
                    p2 = peep_prev(p2);
                }
                if (k > bestk) {
                    bestk = k;
                    best = b1;
                    bstart = lp;
                }
            }
            if (bestk == 0)
                continue;
            /* the copy at best starts at bstart: label it */
            if (bstart->back != NULL && bstart->back->opcode == op_label)
                lab = (long) bstart->back->oper1;
            else {
                lp = (struct ocode *) xalloc(sizeof(struct ocode));
                lp->opcode = op_label;
                lab = (long) nextlabel++;
                lp->oper1 = (struct amode *) lab;
                lp->oper2 = NULL;
                lp->fwd = bstart;
                lp->back = bstart->back;
                if (bstart->back != NULL)
                    bstart->back->fwd = lp;
                else
                    peep_head = lp;
                bstart->back = lp;
            }
            for (k = 0; k < bestk; k++) {
                p2 = peep_prev(b2);
                while (b2->back != p2) {    /* comments between */
                    nx = b2->back;
                    peep_delete(nx);
                }
                peep_delete(p2);
            }
            b2->oper1 = make_label(lab);
            changed = 1;
        }
        if (!changed)
            break;
        peep_bcc_over();
    }
    peep_bcc_over();
    xj_thread();
}

/*
 * Register value tracking along straight-line code (SAS/C does the same):
 * what each of D0-D7/A0-A7 is known to hold, a copy of another register
 * or the contents of a memory operand.  A load of something a register
 * already holds becomes a register move, or goes; a register copy of an
 * equal register goes.
 *
 *   move.l 8(A2),D0 / beq L / move.l 8(A2),A0  ->  ... / move.l D0,A0
 *   move.l D0,D2 / beq L / move.l D2,D0        ->  (the second move goes)
 *
 * Memory is forgotten at every store and call, registers when written;
 * everything at a label, unless the label is reached only by one
 * conditional branch (its state is that branch's) or only by falling in.
 * No memory value is kept once the translation unit has accessed a
 * volatile object (Expr.c volatile_seen), nor for absolute addresses
 * (custom chips) - only for operands based on a register or a symbol.
 */
struct vt_val {
    int             copy;   /* register id it equals (all 32 bits), or -1 */
    struct amode   *mem;    /* memory operand its low msize bytes equal */
    int             msize;
};

#define VT_N 16

static int
vt_node_eq(a, b)
    struct enode   *a, *b;
{
    if (a == NULL || b == NULL)
        return a == b;
    if (a->nodetype != b->nodetype)
        return 0;
    switch (a->nodetype) {
    case en_icon: case en_labcon: case en_autocon:
        return a->v.i == b->v.i;
    case en_nacon: case en_intrlab:
        return a->v.sp != NULL && b->v.sp != NULL
            && strcmp(a->v.sp, b->v.sp) == 0;
    case en_add: case en_sub:
        return vt_node_eq(a->v.p[0], b->v.p[0])
            && vt_node_eq(a->v.p[1], b->v.p[1]);
    default:
        return 0;
    }
}

/* has the offset a symbol in it (not an absolute address)? */
static int
vt_node_sym(ep)
    struct enode   *ep;
{
    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_labcon:
        return 1;
    case en_nacon:
        return ep->v.sp != NULL && strcmp(ep->v.sp, "_custom") != 0
            && strcmp(ep->v.sp, "_ciaa") != 0 && strcmp(ep->v.sp, "_ciab") != 0;
    case en_add:
        return (vt_node_sym(ep->v.p[0]) && ep->v.p[1] != NULL
                && ep->v.p[1]->nodetype == en_icon)
            || (vt_node_sym(ep->v.p[1]) && ep->v.p[0] != NULL
                && ep->v.p[0]->nodetype == en_icon);
    default:
        return 0;
    }
}

/* a memory operand whose value may be kept in a register */
static int
vt_mem_ok(ap)
    struct amode   *ap;
{
    if (ap == NULL || volatile_seen)
        return 0;
    switch (ap->mode) {
    case am_ind:
        return (int) ap->preg < 8;
    case am_indx:
        if (ap->offset == NULL)
            return 0;
        if ((int) ap->preg >= 8)
            return (int) ap->preg == 8 || (int) ap->preg == 9;  /* Ln(PC) */
        return ap->offset->nodetype == en_icon || vt_node_sym(ap->offset);
    case am_indx2: case am_indx3:
        return (int) ap->preg < 8 && ap->offset != NULL
            && ap->offset->nodetype == en_icon;
    case am_direct:
        return vt_node_sym(ap->offset);
    default:
        return 0;
    }
}

static int
vt_mem_eq(a, b)
    struct amode   *a, *b;
{
    if (a == NULL || b == NULL || a->mode != b->mode || a->preg != b->preg)
        return 0;
    switch (a->mode) {
    case am_ind:
        return 1;
    case am_indx: case am_direct:
        return vt_node_eq(a->offset, b->offset);
    case am_indx2: case am_indx3:
        return a->sreg == b->sreg && a->scale == b->scale
            && vt_node_eq(a->offset, b->offset);
    default:
        return 0;
    }
}

/* registers (ids 0-15) a memory operand is addressed through */
static int
vt_mem_regs(ap)
    struct amode   *ap;
{
    int             m;

    m = 0;
    switch (ap->mode) {
    case am_ind: case am_indx:
        if ((int) ap->preg < 8)
            m |= 1 << (8 + (int) ap->preg);
        break;
    case am_indx2:
        m |= 1 << (8 + (int) ap->preg);
        m |= 1 << (int) ap->sreg;
        break;
    case am_indx3:
        m |= 1 << (8 + (int) ap->preg);
        m |= 1 << (8 + (int) ap->sreg);
        break;
    default:
        break;
    }
    return m;
}

static struct amode *
vt_reg_amode(r)
    int             r;
{
    return r < 8 ? makedreg((enum e_am) r) : makeareg((enum e_am) (r - 8));
}

static void
vt_clear(v)
    struct vt_val  *v;
{
    int             r;

    for (r = 0; r < VT_N; r++) {
        v[r].copy = -1;
        v[r].mem = NULL;
        v[r].msize = 0;
    }
}

/* forget registers in mask w, and everything derived from them */
static void
vt_kill(v, w)
    struct vt_val  *v;
    int             w;
{
    int             r;

    if (w == 0)
        return;
    for (r = 0; r < VT_N; r++) {
        if ((w >> r) & 1) {
            v[r].copy = -1;
            v[r].mem = NULL;
            continue;
        }
        if (v[r].copy >= 0 && ((w >> v[r].copy) & 1))
            v[r].copy = -1;
        if (v[r].mem != NULL && (vt_mem_regs(v[r].mem) & w))
            v[r].mem = NULL;
    }
}

static void
vt_kill_mem(v)
    struct vt_val  *v;
{
    int             r;

    for (r = 0; r < VT_N; r++)
        v[r].mem = NULL;
}

/* opcodes whose register and memory effects vt follows */
static int
vt_known(op)
    enum e_op       op;
{
    switch (op) {
    case op_move: case op_moveq: case op_movea: case op_lea: case op_pea:
    case op_clr: case op_tst: case op_cmp: case op_cmpa: case op_cmpi:
    case op_add: case op_adda: case op_addi: case op_addq: case op_sub:
    case op_suba: case op_subi: case op_subq: case op_and: case op_andi:
    case op_or: case op_ori: case op_eor: case op_eori: case op_not:
    case op_neg: case op_ext: case op_extb: case op_swap: case op_asl:
    case op_asr: case op_lsl: case op_lsr: case op_rol: case op_ror:
    case op_muls: case op_mulu: case op_divs: case op_divu: case op_mulsl:
    case op_mulul: case op_divsl: case op_divul: case op_btst: case op_bset:
    case op_bclr: case op_bchg: case op_jsr: case op_bsr: case op_movem:
    case op_scc: case op_scs: case op_seq: case op_sf: case op_sge:
    case op_sgt: case op_shi: case op_sle: case op_sls: case op_slt:
    case op_smi: case op_sne: case op_spl: case op_st: case op_svc:
    case op_svs:
        return 1;
    default:
        return 0;   /* dbcc, exg, link, asm, float, ... */
    }
}

/* the register (id) holding what ap reads, size len; -1 if none */
static int
vt_find(v, ap, len)
    struct vt_val  *v;
    struct amode   *ap;
    int             len;
{
    int             r;

    if (!vt_mem_ok(ap))
        return -1;
    for (r = 0; r < VT_N; r++)
        if (v[r].mem != NULL && v[r].msize == len && vt_mem_eq(v[r].mem, ap))
            return r;
    return -1;
}

/* registers a and b (ids) are known equal */
static int
vt_equal(v, a, b)
    struct vt_val  *v;
    int             a, b;
{
    if (a == b)
        return 1;
    if (v[a].copy == b || v[b].copy == a
        || (v[a].copy >= 0 && v[a].copy == v[b].copy))
        return 1;
    return v[a].mem != NULL && v[a].msize == 4 && v[b].mem != NULL
        && v[b].msize == 4 && vt_mem_eq(v[a].mem, v[b].mem);
}

/* keep in a what b agrees with */
static void
vt_meet(a, b)
    struct vt_val  *a, *b;
{
    int             r;

    for (r = 0; r < VT_N; r++) {
        if (a[r].copy != b[r].copy)
            a[r].copy = -1;
        if (a[r].mem != NULL && (b[r].mem == NULL || a[r].msize != b[r].msize
                                 || !vt_mem_eq(a[r].mem, b[r].mem)))
            a[r].mem = NULL;
    }
}

/* a branch to lab with state v: what lab may assume */
static void
vt_branch(at, seen, lab, v)
    struct vt_val **at;
    int            *seen;
    long            lab;
    struct vt_val  *v;
{
    seen[lab]++;
    if (at[lab] == NULL) {
        at[lab] = (struct vt_val *) malloc(sizeof(struct vt_val) * VT_N);
        if (at[lab] != NULL)
            memcpy((char *) at[lab], (char *) v, sizeof(struct vt_val) * VT_N);
        else
            seen[lab] = -1000;  /* never trusted */
    }
    else
        vt_meet(at[lab], v);
}

static void
peep_vt()
{
    struct ocode   *ip, *nx, *p;
    struct vt_val   v[VT_N];
    struct vt_val **at;     /* state at the one branch to a label */
    int            *refs, *seen;
    long            lab, maxlab;
    int             live, r, d, s, len, w, del;
    struct amode   *ap;

    maxlab = 0;
    for (p = peep_head; p != NULL; p = p->fwd)
        if (p->opcode == op_label && (long) p->oper1 > maxlab)
            maxlab = (long) p->oper1;
    refs = (int *) calloc((unsigned) maxlab + 1, sizeof(int));
    seen = (int *) calloc((unsigned) maxlab + 1, sizeof(int));
    at = (struct vt_val **) calloc((unsigned) maxlab + 1,
                                   sizeof(struct vt_val *));
    if (refs == NULL || at == NULL || seen == NULL) {
        free((char *) refs);
        free((char *) seen);
        free((char *) at);
        return;
    }
    for (p = peep_head; p != NULL; p = p->fwd) {
        for (r = 0; r < 2; r++) {
            ap = r ? p->oper2 : p->oper1;
            if (p->opcode == op_label || ap == NULL)
                continue;
            if (of_labref(ap, &lab) && lab >= 0 && lab <= maxlab)
                refs[lab] += p->opcode == op_dc ? 2 : 1;
        }
    }
    vt_clear(v);
    live = 1;
    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (is_comment(ip->opcode))
            continue;
        if (ip->opcode == op_label) {
            lab = (long) ip->oper1;
            /*
             * Every branch to it already passed (none from below): what
             * they and the fall-through agree on.
             */
            if (lab < 0 || lab > maxlab)
                vt_clear(v);
            else if (refs[lab] == 0) {
                if (!live)
                    vt_clear(v);
            }
            else if (seen[lab] != refs[lab] || at[lab] == NULL)
                vt_clear(v);
            else if (live)
                vt_meet(v, at[lab]);
            else
                memcpy((char *) v, (char *) at[lab], sizeof(v));
            live = 1;
            continue;
        }
        if (!live)
            vt_clear(v);    /* code no label reaches */
        live = 1;
        if (peep_is_bcc(ip->opcode) || ip->opcode == op_bra) {
            lab = peep_target(ip);
            if (lab >= 0 && lab <= maxlab)
                vt_branch(at, seen, lab, v);
            if (ip->opcode == op_bra)
                live = 0;
            continue;
        }
        if (ip->opcode == op_jmp
            || ip->opcode == op_rts || ip->opcode == op_rte
            || ip->opcode == op_rtr) {
            live = 0;
            continue;
        }
        if (!vt_known(ip->opcode)) {
            vt_clear(v);
            continue;
        }
        len = ip->length;
        del = 0;
        /* a load of what a register holds */
        if ((ip->opcode == op_move || ip->opcode == op_movea)
            && (len == 1 || len == 2 || len == 4) && ip->oper2 != NULL
            && (s = vt_find(v, ip->oper1, len)) >= 0
            && !(len == 1 && s >= 8)) {
            d = peep_reg_id(ip->oper2);
            if (d == s && (d >= 8 || peep_flags_dead(ip)))
                del = 1;
            else if (d == s) {
                ip->opcode = op_tst;
                ip->oper1 = ip->oper2;
                ip->oper2 = NULL;
                continue;   /* nothing changes */
            }
            else
                ip->oper1 = vt_reg_amode(s);
        }
        /* cmp/add/sub/and/or/tst reading what a register holds */
        else if ((ip->opcode == op_cmp || ip->opcode == op_add
                  || ip->opcode == op_sub || ip->opcode == op_and
                  || ip->opcode == op_or)
                 && (len == 1 || len == 2 || len == 4)
                 && ip->oper2 != NULL && ip->oper2->mode == am_dreg
                 && (s = vt_find(v, ip->oper1, len)) >= 0
                 && (s < 8 || (len != 1 && ip->opcode != op_and
                               && ip->opcode != op_or)))
            ip->oper1 = vt_reg_amode(s);
        else if (ip->opcode == op_tst && (len == 1 || len == 2 || len == 4)
                 && (s = vt_find(v, ip->oper1, len)) >= 0 && s < 8)
            ip->oper1 = vt_reg_amode(s);
        /* a copy between registers already equal */
        if (!del && (ip->opcode == op_move || ip->opcode == op_movea)
            && len == 4 && (s = peep_reg_id(ip->oper1)) >= 0
            && (d = peep_reg_id(ip->oper2)) >= 0 && s != 15 && d != 15
            && vt_equal(v, s, d) && (d >= 8 || peep_flags_dead(ip)))
            del = 1;
        if (del) {
            peep_delete(ip);
            continue;
        }
        /* what it changes */
        if (ip->opcode == op_jsr || ip->opcode == op_bsr) {
            struct amode   *base;
            int             bsz;

            /*
             * A library call (jsr -lvo(A6)) keeps A6, and cannot change
             * the variable the base came from (nothing passed it its
             * address): the next call through it needs no reload.
             */
            base = NULL;
            bsz = 0;
            if (ip->opcode == op_jsr && ip->oper1 != NULL
                && ip->oper1->mode == am_indx && (int) ip->oper1->preg == 6
                && v[14].mem != NULL && v[14].msize == 4
                && v[14].mem->mode == am_direct) {
                base = v[14].mem;
                bsz = v[14].msize;
            }
            vt_kill(v, 0x0303 | 0x8000);
            vt_kill_mem(v);
            if (base != NULL) {
                v[14].mem = base;
                v[14].msize = bsz;
            }
            continue;
        }
        if (ip->opcode == op_movem) {
            if (ip->oper2 != NULL && ip->oper2->mode == am_mask) {
                w = (int) ((long) ip->oper2->offset & 0xffffL);
                vt_kill(v, w | 0x8000);
            }
            else
                vt_kill(v, 0x8000);     /* a save: no register changes */
            continue;
        }
        w = peep_dwrites(ip) | (peep_awrites(ip) << 8);
        if (ip->opcode == op_pea)
            w |= 0x8000;
        if (peep_writes_mem(ip))
            vt_kill_mem(v);
        vt_kill(v, w);
        if (ip->opcode != op_move && ip->opcode != op_movea)
            continue;
        d = peep_reg_id(ip->oper2);
        s = peep_reg_id(ip->oper1);
        if (d >= 0 && d != 15) {
            if (s >= 0 && s != 15 && len == 4) {
                v[d].copy = s;
                v[d].mem = v[s].mem;
                v[d].msize = v[s].msize;
            }
            else if (s >= 0 && s != 15 && v[s].mem != NULL
                     && v[s].msize == len && !(len == 1 && d >= 8)) {
                v[d].mem = v[s].mem;    /* low bytes copied */
                v[d].msize = len;
            }
            else if (vt_mem_ok(ip->oper1)
                     && !((vt_mem_regs(ip->oper1) >> d) & 1)
                     && (d < 8 || len != 1)) {
                v[d].mem = ip->oper1;
                v[d].msize = len;
            }
        }
        else if (s >= 0 && s != 15 && vt_mem_ok(ip->oper2)
                 && !(len == 1 && s >= 8)) {
            /* a store: the register holds what it wrote */
            v[s].mem = ip->oper2;
            v[s].msize = len;
        }
    }
    for (lab = 0; lab <= maxlab; lab++)
        free((char *) at[lab]);
    free((char *) at);
    free((char *) refs);
    free((char *) seen);
}

static void
peep_frame_fwd()
{
    struct ocode   *ip, *p, *delete_after;
    long            esc, off, o2;
    int             n, wmask, rr;
    struct amode   *ap;

    if (peep_head == NULL)
        return;
    delete_after = NULL;
    esc = peep_frame_escape();
    for (ip = peep_head; ip != NULL; ip = ip->fwd) {
        if (delete_after != NULL) {
            peep_delete(delete_after);
            delete_after = NULL;
        }
        if (!peep_fwd_user(ip) || !peep_frame_slot(ip->oper1, &off))
            continue;
        wmask = 0;
        /* back along the fall-through path: a bcc is passed, a label not */
        for (p = peep_prev(ip), n = 0; p != NULL && n < 24; p = peep_prev(p), n++) {
            if (p->opcode == op_label || p->opcode == op_bra
                || p->opcode == op_jsr
                || p->opcode == op_bsr || p->opcode == op_rts
                || p->opcode == op_jmp || p->opcode == op_asm
                || p->opcode == op_dc || p->opcode == op_movem
                || p->opcode == op_link || p->opcode == op_unlk
                || peep_reads_cc(p->opcode, 1))
                break;
            /* the slot was loaded into a register: same value */
            if (p->opcode == op_move && p->length == 4
                && (rr = peep_reg_id(p->oper2)) >= 0
                && equal_address(p->oper1, ip->oper1)) {
                if (!((wmask >> rr) & 1))
                    peep_fwd_use(ip, p, p->oper2, &delete_after);
                break;
            }
            /* the slot was stored from a register */
            if (p->opcode == op_move && p->length == 4
                && (rr = peep_reg_id(p->oper1)) >= 0
                && equal_address(p->oper2, ip->oper1)) {
                if (!((wmask >> rr) & 1))
                    peep_fwd_use(ip, p, p->oper1, &delete_after);
                break;
            }
            if (peep_writes_mem(p)) {
                ap = p->oper2 != NULL ? p->oper2 : p->oper1;
                if (peep_frame_slot(ap, &o2)) {
                    if (o2 < off + 4 && off < o2 + peep_bytes(p))
                        break;      /* overlaps the slot */
                }
                else if (off + 4 > esc)
                    break;          /* may alias through a pointer */
            }
            wmask |= peep_dwrites(p) | (peep_awrites(p) << 8);
        }
    }

    if (delete_after != NULL)
        peep_delete(delete_after);
    peep_dead_slots();
}

/* stores to local slots nothing reads */
static void
peep_dead_slots()
{
    struct ocode   *ip, *p, *nx;
    long            esc, off, o2;
    int             len, live, k;
    struct amode   *ap;

    esc = peep_frame_escape();
    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_move || !peep_frame_slot(ip->oper2, &off)
            || off >= 0)
            continue;
        len = peep_bytes(ip);
        if (off + len > esc)
            continue;
        live = 0;
        for (p = peep_head; p != NULL && !live; p = p->fwd) {
            if (p == ip || p->opcode == op_label || is_comment(p->opcode))
                continue;
            for (k = 0; k < 2; k++) {
                ap = k ? p->oper2 : p->oper1;
                if (!peep_frame_slot(ap, &o2))
                    continue;
                /* a plain store to it is not a read */
                if (k == 1 && p->opcode == op_move)
                    continue;
                /* reads its width (8 if unusual); movem has none fixed */
                if (p->opcode == op_movem
                    || (o2 < off + len
                        && off < o2 + (p->length == 1 || p->length == 2
                                       || p->length == 4 ? p->length : 8)))
                    live = 1;
            }
        }
        if (live || !peep_flags_dead(ip))
            continue;
        if (ip->oper1->mode == am_ainc && (int) ip->oper1->preg == 7
            && len == 4) {
            /* a pop: the stack must still move */
            ip->opcode = op_addq;
            ip->length = 2;
            ip->oper1 = make_immed(4L);
            ip->oper2 = makeareg((enum e_am) 7);
        }
        else if (ip->oper1->mode != am_ainc && ip->oper1->mode != am_adec)
            peep_delete(ip);
    }
}

/*
 * move.l <ea>,Dt / op.l Dt,Dn  ->  op.l <ea>,Dn   (op: add sub and or)
 * when Dt is dead after.  Leaves "move.l (A2),D0 / add.l D0,D2" all over.
 */
static void
peep_fold_load()
{
    struct ocode   *ip, *q, *nx;
    int             t;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_move || ip->length != 4 || ip->oper1 == NULL
            || ip->oper2 == NULL || ip->oper2->mode != am_dreg)
            continue;
        t = (int) ip->oper2->preg;
        q = peep_next(ip);
        if (q == NULL || q->length != 4 || !peep_is_d(q->oper1, t)
            || q->oper2 == NULL || q->oper2->mode != am_dreg
            || peep_is_d(q->oper2, t))
            continue;
        switch (q->opcode) {
        case op_add:
        case op_sub:
            break;
        case op_and:
        case op_or:
            if (ip->oper1->mode == am_areg)
                continue;   /* no and.l An,Dn */
            break;
        default:
            continue;
        }
        if (ip->oper1->mode == am_mask || ip->oper1->mode == am_pair
            || peep_mentions_d(ip->oper1, t) || !peep_dreg_dead(q, t))
            continue;
        q->oper1 = ip->oper1;
        peep_delete(ip);
    }
}

/* the branch taken on the opposite condition, or op_bra if none */
static enum e_op
peep_rev_bcc(op)
    enum e_op       op;
{
    switch (op) {
    case op_beq: return op_bne;
    case op_bne: return op_beq;
    case op_blt: return op_bge;
    case op_bge: return op_blt;
    case op_ble: return op_bgt;
    case op_bgt: return op_ble;
    case op_bhi: return op_bls;
    case op_bls: return op_bhi;
    case op_bcs: return op_bcc;
    case op_bcc: return op_bcs;
    case op_bmi: return op_bpl;
    case op_bpl: return op_bmi;
    case op_bvs: return op_bvc;
    case op_bvc: return op_bvs;
    }
    return op_bra;
}

static int
peep_is_labref(ap)
    struct amode   *ap;
{
    return ap != NULL && ap->mode == am_direct && ap->offset != NULL
        && ap->offset->nodetype == en_labcon;
}

/*
 * bcc L1 / bra L2 / L1:  ->  b!cc L2 / L1:   (4 bytes and a taken
 * branch; if/else and && chains left 800 of these in mbed TLS).
 */
static void
peep_bcc_over()
{
    struct ocode   *ip, *br, *p;
    enum e_op       rev;

    for (ip = peep_head; ip != NULL; ip = ip->fwd) {
        rev = peep_rev_bcc(ip->opcode);
        if (rev == op_bra || !peep_is_labref(ip->oper1))
            continue;
        br = peep_next(ip);
        if (br == NULL || br->opcode != op_bra || !peep_is_labref(br->oper1))
            continue;
        for (p = peep_next(br); p != NULL && p->opcode == op_label;
             p = peep_next(p)) {
            if ((long) p->oper1 == ip->oper1->offset->v.i) {
                ip->opcode = rev;
                ip->oper1 = br->oper1;
                peep_delete(br);
                break;
            }
        }
    }
}

/*
 * move.l An,Dt / add.l #k,Dt / move.l Dt,Am     ->  lea k(An),Am
 * move.l An,Dt / add.l #k,Dt / move.l Dt,-(A7)  ->  pea k(An)
 * when Dt is dead and no flag is read: pointer + constant evaluated in
 * a data register (330 in mbed TLS, 8 bytes saved each).
 */
static void
peep_addr_add()
{
    struct ocode   *ip, *ad, *mv, *nx;
    struct amode   *ap;
    unsigned long   u;
    long            k;
    int             t;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_move || ip->length != 4 || ip->oper1 == NULL
            || ip->oper1->mode != am_areg || ip->oper2 == NULL
            || ip->oper2->mode != am_dreg)
            continue;
        t = (int) ip->oper2->preg;
        ad = peep_next(ip);
        if (ad == NULL || (ad->opcode != op_add && ad->opcode != op_addq)
            || ad->length != 4 || !peep_is_d(ad->oper2, t)
            || !peep_imm32(ad->oper1, &u))
            continue;
        k = (u & 0x80000000UL) ? -(long) (~u & 0xFFFFFFFFUL) - 1L : (long) u;
        if (k < -32768L || k > 32767L)
            continue;
        mv = peep_next(ad);
        if (mv == NULL || mv->opcode != op_move || mv->length != 4
            || !peep_is_d(mv->oper1, t) || mv->oper2 == NULL)
            continue;
        if (!(mv->oper2->mode == am_areg
              || (mv->oper2->mode == am_adec && (int) mv->oper2->preg == 7)))
            continue;
        if (!peep_dreg_dead(mv, t) || !peep_flags_dead(mv))
            continue;
        ap = copy_addr(ip->oper1);
        if (k == 0) {
            ap->mode = am_ind;
        } else {
            ap->mode = am_indx;
            ap->offset = makenode(en_icon, k, NULL);
        }
        if (mv->oper2->mode == am_areg) {
            mv->opcode = op_lea;
        } else {
            mv->opcode = op_pea;
            mv->oper2 = NULL;
        }
        mv->length = 0;
        mv->oper1 = ap;
        nx = mv;
        peep_delete(ad);
        peep_delete(ip);
    }
}

/*
 * move.l An,An is nothing (movea sets no flags).
 * while (n--):  move.l Dn,Dt / subq.l #1,Dn / tst.l Dt / beq L
 *           ->  subq.l #1,Dn / bcs L     (old n == 0 iff the subtract
 * borrows; bne -> bcc), when Dt is dead after the branch.
 * while (n-- > 0): the same with ble -> blt and bgt -> bge.
 */
static void
peep_postdec()
{
    struct ocode   *ip, *sq, *ts, *br, *nx, *p;
    unsigned long   u;
    int             t, n, budget;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_move || ip->oper1 == NULL || ip->oper2 == NULL)
            continue;
        if (ip->oper1->mode == am_areg && ip->oper2->mode == am_areg
            && ip->oper1->preg == ip->oper2->preg) {
            peep_delete(ip);
            continue;
        }
        if (ip->length != 4 || ip->oper1->mode != am_dreg
            || ip->oper2->mode != am_dreg)
            continue;
        n = (int) ip->oper1->preg;
        t = (int) ip->oper2->preg;
        if (n == t)
            continue;
        sq = peep_next(ip);
        if (sq == NULL || sq->opcode != op_subq || sq->length != 4
            || !peep_is_d(sq->oper2, n) || !peep_imm32(sq->oper1, &u)
            || u != 1UL)
            continue;
        ts = peep_next(sq);
        if (ts == NULL || ts->opcode != op_tst || ts->length != 4
            || !peep_is_d(ts->oper1, t))
            continue;
        br = peep_next(ts);
        if (br == NULL || (br->opcode != op_beq && br->opcode != op_bne
                           && br->opcode != op_ble && br->opcode != op_bgt))
            continue;
        budget = 200;   /* from the bcc itself: both arms */
        if (!peep_dreg_dead_from(br, t, &budget))
            continue;
        p = peep_next(br);
        if (p != NULL && (peep_reads_cc(p->opcode, 0)
                          || peep_reads_cc(p->opcode, 1)))
            continue;
        /*
         * subq #1 sets the flags of cmp #1 on the old n (N^V exact):
         * n == 0 borrows; n <= 0 is n < 1, n > 0 is n >= 1.
         */
        switch (br->opcode) {
        case op_beq: br->opcode = op_bcs; break;
        case op_bne: br->opcode = op_bcc; break;
        case op_ble: br->opcode = op_blt; break;
        default:     br->opcode = op_bge; break;
        }
        nx = br;
        peep_delete(ts);
        peep_delete(ip);
    }
}

/* any mention of Ar in ap (movem masks by their bit) */
static int
peep_mentions_a(ap, r)
    struct amode   *ap;
    int             r;
{
    if (ap == NULL)
        return 0;
    switch (ap->mode) {
    case am_areg: case am_ind: case am_ainc: case am_adec:
    case am_indx: case am_indx2:
        return (int) ap->preg == r;
    case am_indx3:
        return (int) ap->preg == r || (int) ap->sreg == r;
    case am_mask:
        return (((long) ap->offset) >> (8 + r)) & 1;
    case am_pair:
        return 1;
    default:
        return 0;
    }
}

/*
 * True if A0 or A1 (r < 2) is overwritten before it is read on every
 * path from p.  rts ends it (results are in D0/D1); a call may take
 * A0/A1 as arguments.  Same walk as peep_dreg_dead_from.
 */
static int
peep_areg_dead_from(p, r, budget)
    struct ocode   *p;
    int             r;
    int            *budget;
{
    long            lab;

    if (r > 1)
        return 0;
    while (p != NULL) {
        if (--*budget <= 0)
            return 0;
        if (is_comment(p->opcode) || p->opcode == op_label) {
            p = p->fwd;
            continue;
        }
        if (p->opcode == op_bra) {
            if ((lab = peep_target(p)) < 0)
                return 0;
            p = peep_find_label(lab);
            continue;
        }
        if (peep_is_bcc(p->opcode)) {
            if ((lab = peep_target(p)) < 0
                || !peep_areg_dead_from(peep_find_label(lab), r, budget))
                return 0;
            p = p->fwd;
            continue;
        }
        switch (p->opcode) {
        case op_rts:
            /* a double _Complex result is in D0:D1 and A0:A1 */
            return !(lastfunc != NULL && lastfunc->tp != NULL
                     && IS_CPLX(lastfunc->tp->btp)
                     && type_size(lastfunc->tp->btp) > 8);
        case op_rte: case op_rtr: case op_jmp: case op_asm: case op_dc:
        case op_jsr: case op_bsr:
        case op_dbcc: case op_dbcs: case op_dbeq: case op_dbf: case op_dbge:
        case op_dbgt: case op_dbhi: case op_dble: case op_dbls: case op_dbmi:
        case op_dbne: case op_dbpl: case op_dbra: case op_dbt: case op_dbvc:
        case op_dbvs:
            return 0;
        default:
            break;
        }
        if (p->opcode == op_movem && p->oper2 != NULL
            && p->oper2->mode == am_mask && !peep_mentions_a(p->oper1, r)) {
            if (peep_mentions_a(p->oper2, r))
                return 1;   /* movem.l (Ax)+,mask: loads Ar whole */
            p = p->fwd;
            continue;
        }
        if (peep_mentions_a(p->oper1, r))
            return 0;
        if (p->oper2 != NULL) {
            if (p->oper2->mode == am_areg && (int) p->oper2->preg == r) {
                if ((p->opcode == op_move || p->opcode == op_movea)
                    && p->length == 4)
                    return 1;
                if (p->opcode == op_lea)
                    return 1;
                return 0;   /* adda and the like read it */
            }
            if (peep_mentions_a(p->oper2, r))
                return 0;
        }
        p = p->fwd;
    }
    return 0;
}

/* instructions that take (An)+ wherever they take (An) */
static int
peep_postinc_op(op)
    enum e_op       op;
{
    switch (op) {
    case op_move: case op_movea: case op_clr: case op_tst: case op_add:
    case op_adda: case op_sub: case op_suba: case op_and: case op_or:
    case op_eor: case op_cmp: case op_cmpa: case op_addq: case op_subq:
    case op_neg: case op_not:
        return 1;
    default:
        return 0;
    }
}

/*
 * *p++ through a copy:  move.l Ap,At / addq #k,Ap / ... / op (At)
 *                   ->  ... / op (Ap)+
 * k being the access size, when nothing in between mentions Ap or At,
 * the op mentions At once and Ap not at all, and At is dead after it.
 * Address register moves and adds set no flags.
 */
static void
peep_postinc()
{
    struct ocode   *ip, *ad, *us, *nx;
    struct amode  **pp;
    unsigned long   u;
    int             ap, at, n, budget;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_move || ip->length != 4 || ip->oper1 == NULL
            || ip->oper1->mode != am_areg || ip->oper2 == NULL
            || ip->oper2->mode != am_areg)
            continue;
        ap = (int) ip->oper1->preg;
        at = (int) ip->oper2->preg;
        if (ap == at || ap == 7 || at > 1)
            continue;
        ad = peep_next(ip);
        if (ad == NULL || (ad->opcode != op_addq && ad->opcode != op_add
                           && ad->opcode != op_adda)
            || ad->oper2 == NULL || ad->oper2->mode != am_areg
            || (int) ad->oper2->preg != ap || !peep_imm32(ad->oper1, &u)
            || (u != 1UL && u != 2UL && u != 4UL))
            continue;
        /* the first instruction after the add that mentions At */
        n = 0;
        for (us = peep_next(ad); us != NULL && n < 8; us = peep_next(us), ++n) {
            if (us->opcode == op_label || us->opcode == op_dc
                || us->opcode == op_asm || us->opcode == op_jsr
                || us->opcode == op_bsr || us->opcode == op_bra
                || us->opcode == op_jmp || us->opcode == op_rts
                || peep_is_bcc(us->opcode) || peep_reads_cc(us->opcode, 0))
                break;
            if (peep_mentions_a(us->oper1, at) || peep_mentions_a(us->oper2, at)
                || peep_mentions_a(us->oper1, ap)
                || peep_mentions_a(us->oper2, ap))
                break;
        }
        if (us == NULL || n >= 8 || !peep_postinc_op(us->opcode)
            || (long) us->length != (long) u)
            continue;
        if (peep_mentions_a(us->oper1, ap) || peep_mentions_a(us->oper2, ap))
            continue;
        if (us->oper1 != NULL && us->oper1->mode == am_ind
            && (int) us->oper1->preg == at
            && !peep_mentions_a(us->oper2, at))
            pp = &us->oper1;
        else if (us->oper2 != NULL && us->oper2->mode == am_ind
                 && (int) us->oper2->preg == at
                 && !peep_mentions_a(us->oper1, at))
            pp = &us->oper2;
        else
            continue;
        budget = 200;
        if (!peep_areg_dead_from(us->fwd, at, &budget))
            continue;
        *pp = copy_addr(*pp);
        (*pp)->mode = am_ainc;
        (*pp)->preg = (enum e_am) ap;
        peep_delete(ad);
        peep_delete(ip);
    }
}

/* the 32-bit value of an immediate integer operand */
static int
peep_imm32(ap, vp)
    struct amode   *ap;
    unsigned long  *vp;
{
    if (ap == NULL || ap->mode != am_immed || ap->offset == NULL
        || ap->offset->nodetype != en_icon)
        return 0;
    *vp = (unsigned long) ap->offset->v.i & 0xFFFFFFFFUL;
    return 1;
}

/*
 * Bits of Dr known to be zero just after p, looking back through
 * straight-line code.  0 means nothing is known.
 */
static unsigned long
peep_zero_bits(p, r, depth)
    struct ocode   *p;
    int             r, depth;
{
    unsigned long   v, z;

    if (p == NULL || depth > 6)
        return 0UL;
    switch (p->opcode) {
    case op_moveq:
        if (peep_is_d(p->oper2, r))
            return peep_imm32(p->oper1, &v) ? ~v & 0xFFFFFFFFUL : 0UL;
        break;
    case op_clr:
        if (peep_is_d(p->oper1, r)) {
            if (p->length == 4)
                return 0xFFFFFFFFUL;
            z = peep_zero_bits(peep_prev(p), r, depth + 1);
            return z | (p->length == 2 ? 0xFFFFUL : 0xFFUL);
        }
        break;
    case op_move:
        if (peep_is_d(p->oper2, r)) {
            if (p->length == 4)
                return peep_imm32(p->oper1, &v) ? ~v & 0xFFFFFFFFUL : 0UL;
            if (p->length != 1 && p->length != 2)
                return 0UL;
            z = peep_zero_bits(peep_prev(p), r, depth + 1);
            /* low 8 or 16 bits now unknown (shifts, not a 0xFFFF0000
             * literal: validate_m68k_asm flags #-65536 as poison) */
            return p->length == 2 ? (z >> 16) << 16 : (z >> 8) << 8;
        }
        break;
    case op_and:
        if (peep_is_d(p->oper2, r)) {
            if (p->length != 4 || !peep_imm32(p->oper1, &v))
                return 0UL;
            return peep_zero_bits(peep_prev(p), r, depth + 1) | ~v
                & 0xFFFFFFFFUL;
        }
        break;
    case op_lsr:
        if (peep_is_d(p->oper2, r)) {
            if (p->length != 4 || !peep_imm32(p->oper1, &v) || v < 1
                || v > 8)
                return 0UL;
            z = peep_zero_bits(peep_prev(p), r, depth + 1);
            return ~((~z & 0xFFFFFFFFUL) >> (int) v) & 0xFFFFFFFFUL;
        }
        break;
    case op_swap:
        if (peep_is_d(p->oper1, r)) {
            z = peep_zero_bits(peep_prev(p), r, depth + 1);
            return ((z << 16) | (z >> 16)) & 0xFFFFFFFFUL;
        }
        break;
    case op_label: case op_jsr: case op_bsr: case op_exg: case op_movem:
    case op_asm: case op_dc: case op_dbra: case op_dbf: case op_dbt:
        return 0UL;
    default:
        break;
    }
    /* another instruction: passes Dr through only if Dr is not its dest */
    if (p->oper2 != NULL ? peep_mentions_d(p->oper2, r)
        : peep_mentions_d(p->oper1, r))
        return 0UL;
    if (p->oper1 != NULL && (p->oper1->mode == am_mask
                             || p->oper1->mode == am_pair))
        return 0UL;
    return peep_zero_bits(peep_prev(p), r, depth + 1);
}

/*
 * and.l #a,Dn / and.l #b,Dn  is  and.l #a&b,Dn  (byte casts back to
 * back), and an and.l #m,Dn that only clears bits already known zero
 * (lsr, moveq/move.b zero-extension, clr.w+swap) is deleted when no
 * flag it sets is read.
 */
static void
peep_mask()
{
    struct ocode   *ip, *p, *nx;
    unsigned long   a, b;
    int             r;

    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (ip->opcode != op_and || ip->length != 4
            || !peep_imm32(ip->oper1, &a) || ip->oper2 == NULL
            || ip->oper2->mode != am_dreg)
            continue;
        r = (int) ip->oper2->preg;
        p = peep_prev(ip);
        if (p != NULL && p->opcode == op_and && p->length == 4
            && peep_is_d(p->oper2, r) && peep_imm32(p->oper1, &b)) {
            a &= b;
            p->oper1 = make_immed((a & 0x80000000UL)
                                  ? -(long) (~a & 0xFFFFFFFFUL) - 1L
                                  : (long) a);
            peep_delete(ip);
            continue;
        }
        if ((~peep_zero_bits(p, r, 0) & ~a & 0xFFFFFFFFUL) == 0UL
            && peep_flags_dead(ip))
            peep_delete(ip);
    }
}

/*
 * moveq #k,Dn / clr.l Dn  immediately overwritten by  move.l <ea>,Dn
 * (ea not reading Dn): the first is dead.  Zero-extension code left
 * "moveq #0,D0 / move.l x,D0" all over (2 bytes, 4 cycles each).
 */
static void
peep_dead_clear()
{
    struct ocode   *ip, *nx;
    int             r, n;

    n = 0;
    for (ip = peep_head; ip != NULL; ip = nx) {
        nx = ip->fwd;
        if (++n > 200000)
            break;
        if (nx == NULL || (ip->oper2 == NULL && ip->opcode != op_clr))
            continue;
        if (ip->opcode == op_moveq
            || (ip->opcode == op_move && ip->length == 4
                && ip->oper1 != NULL && ip->oper1->mode == am_immed))
            ;
        else if (ip->opcode == op_clr && ip->length == 4)
            ;
        else
            continue;
        if (ip->opcode == op_clr) {
            if (ip->oper1 == NULL || ip->oper1->mode != am_dreg)
                continue;
            r = (int) ip->oper1->preg;
        }
        else {
            if (ip->oper2->mode != am_dreg)
                continue;
            r = (int) ip->oper2->preg;
        }
        if (nx->opcode != op_move || nx->length != 4
            || nx->oper1 == NULL || nx->oper2 == NULL
            || nx->oper2->mode != am_dreg || (int) nx->oper2->preg != r
            || peep_amode_has_dreg(nx->oper1, r))
            continue;
        peep_delete(ip);
    }
}
