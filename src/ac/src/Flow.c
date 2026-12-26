/*
 * Flow.c
 *
 * Register and flag liveness over a whole function's peep list, and the
 * peephole optimizations that need it.  Part of AC; see PeepGen.c opt3().
 *
 * PeepGen's own dead-register questions walk forward from one instruction
 * and give up in branchy code.  Here one backward dataflow pass answers
 * them all: after flow_live() every instruction's live field holds what is
 * read later on some path.
 *
 *   bits 0-7    D0-D7, bits 0-7 of the register
 *   bits 8-15   D0-D7, bits 8-15
 *   bits 16-23  D0-D7, bits 16-31
 *   bits 24-31  A0-A7
 *
 * livef holds the condition codes the same way (FL_*).  An instruction
 * not understood reads everything, so what is not known stays safe.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

#define FL_Z    1
#define FL_N    2
#define FL_VC   4
#define FL_X    8
#define FL_NZVC 7
#define FL_ALL  15

#define R_ALL   0xFFFFFFFFUL
#define R_D(r)  (0x010101UL << (r))
#define R_A(r)  (1UL << (24 + (r)))
#define R_CALL  (R_D(0) | R_D(1) | R_A(0) | R_A(1))

extern struct ocode *peep_head, *peep_tail;
extern char    *xalloc();
extern struct amode *copy_addr(), *make_immed(), *makedreg(), *makeareg();
extern struct enode *makenode();
extern SYM     *gsearch();
extern char    *pragma_base_of();
extern int      asm_fn_regs();
extern int      type_size();
extern int      is_comment();
extern int      equal_address();
extern int      peep_ret_d0_only();
extern int      peep_void_func();
static int      fl_field();

extern int      volatile_seen, union_seen, alias_any;

/* one per label number of the function: where it is, what is live there */
struct fl_label {
    struct ocode   *at;
    unsigned long   live;
    int             flags;
};

static struct fl_label *fl_tab;
static long     fl_base, fl_count;

static struct ocode *
fl_next(p)
    struct ocode   *p;
{
    for (p = p->fwd; p != NULL && is_comment(p->opcode); p = p->fwd)
        ;
    return p;
}

static struct ocode *
fl_prev(p)
    struct ocode   *p;
{
    for (p = p->back; p != NULL && is_comment(p->opcode); p = p->back)
        ;
    return p;
}

static void
fl_delete(p)
    struct ocode   *p;
{
    if (p->back != NULL)
        p->back->fwd = p->fwd;
    else
        peep_head = p->fwd;
    if (p->fwd != NULL)
        p->fwd->back = p->back;
    else
        peep_tail = p->back;
}

/* the 32-bit value of an integer immediate */
static int
fl_imm(ap, vp)
    struct amode   *ap;
    unsigned long  *vp;
{
    if (ap == NULL || ap->mode != am_immed || ap->offset == NULL
        || ap->offset->nodetype != en_icon)
        return 0;
    *vp = (unsigned long) ap->offset->v.i & 0xFFFFFFFFUL;
    return 1;
}

static int
fl_is(ap, mode, r)
    struct amode   *ap;
    enum e_am       mode;
    int             r;
{
    return ap != NULL && ap->mode == mode && (int) ap->preg == r;
}

/* 0-7 Dn, 8-15 An, -1 */
static int
fl_reg(ap)
    struct amode   *ap;
{
    if (ap == NULL || (int) ap->preg > 7)
        return -1;
    if (ap->mode == am_dreg)
        return (int) ap->preg;
    if (ap->mode == am_areg)
        return 8 + (int) ap->preg;
    return -1;
}

static struct amode *
fl_mkreg(r)
    int             r;
{
    return r < 8 ? makedreg((enum e_am) r) : makeareg((enum e_am) (r - 8));
}

/* live bits of a whole register, 0-7 Dn, 8-15 An */
static unsigned long
fl_bits(r)
    int             r;
{
    return r < 8 ? R_D(r) : R_A(r - 8);
}

/* the parts of Dr an operation of len bytes touches */
static unsigned long
fl_part(r, len)
    int             r, len;
{
    if (len == 1)
        return 1UL << r;
    if (len == 2)
        return 0x0101UL << r;
    return R_D(r);
}

/* registers an operand's address is made from */
static unsigned long
fl_addr(ap)
    struct amode   *ap;
{
    unsigned long   m;

    if (ap == NULL)
        return 0UL;
    m = 0UL;
    switch (ap->mode) {
    case am_ind: case am_ainc: case am_adec: case am_indx:
        if ((int) ap->preg < 8)
            m = R_A((int) ap->preg);
        break;
    case am_indx2:
        if ((int) ap->preg < 8)
            m = R_A((int) ap->preg);
        m |= R_D((int) ap->sreg);
        break;
    case am_indx3:
        if ((int) ap->preg < 8)
            m = R_A((int) ap->preg);
        if ((int) ap->sreg < 8)
            m |= R_A((int) ap->sreg);
        break;
    default:
        break;
    }
    return m;
}

/* every register an operand names, whole */
static unsigned long
fl_names(ap)
    struct amode   *ap;
{
    unsigned long   m;
    int             k;

    if (ap == NULL)
        return 0UL;
    switch (ap->mode) {
    case am_dreg:
        return R_D((int) ap->preg);
    case am_areg:
        return (int) ap->preg < 8 ? R_A((int) ap->preg) : 0UL;
    case am_freg:
        return R_D(0) | R_D(1);
    case am_pair:
        return R_D((int) ap->preg) | R_D((int) ap->sreg);
    case am_mask:
        m = 0UL;
        for (k = 0; k < 16; k++)
            if (((long) ap->offset >> k) & 1L)
                m |= fl_bits(k);
        return m;
    default:
        return fl_addr(ap);
    }
}

/* a source operand of len bytes: what it reads */
static unsigned long
fl_src(ap, len)
    struct amode   *ap;
    int             len;
{
    if (ap != NULL && ap->mode == am_dreg)
        return fl_part((int) ap->preg, len);
    return fl_names(ap);
}

static int
fl_is_bcc(op)
    enum e_op       op;
{
    switch (op) {
    case op_bcc: case op_bcs: case op_beq: case op_bge: case op_bgt:
    case op_bhi: case op_ble: case op_bls: case op_blt: case op_bmi:
    case op_bne: case op_bpl: case op_bvc: case op_bvs:
        return 1;
    default:
        return is_fpu_bcc(op);
    }
}

/* the flags a bcc or scc reads */
static int
fl_cc(op)
    enum e_op       op;
{
    switch (op) {
    case op_beq: case op_bne: case op_seq: case op_sne:
        return FL_Z;
    case op_bmi: case op_bpl: case op_smi: case op_spl:
        return FL_N;
    case op_bcc: case op_bcs: case op_bvc: case op_bvs:
    case op_scc: case op_scs: case op_svc: case op_svs:
        return FL_VC;
    case op_bhi: case op_bls: case op_shi: case op_sls:
        return FL_Z | FL_VC;
    case op_bge: case op_blt: case op_sge: case op_slt:
        return FL_N | FL_VC;
    case op_st: case op_sf:
        return 0;
    default:
        return is_fpu_op(op) ? 0 : FL_NZVC;
    }
}

static struct fl_label *
fl_target(p)
    struct ocode   *p;
{
    long            k;

    if (p->oper1 == NULL || p->oper1->mode != am_direct
        || p->oper1->offset == NULL
        || p->oper1->offset->nodetype != en_labcon)
        return NULL;
    k = p->oper1->offset->v.i - fl_base;
    if (k < 0 || k >= fl_count || fl_tab[k].at == NULL)
        return NULL;
    return &fl_tab[k];
}

/*
 * Registers a call may read as arguments, R_ALL if that is not known (a
 * library vector, a runtime helper, a call through a pointer).  A plain C
 * function reads the stack.
 */
static unsigned long
fl_call_args(p)
    struct ocode   *p;
{
    struct amode   *ap;
    SYM            *sp, *q;
    char           *nm;
    int             regs[16], n, k, nd, na;
    unsigned long   m;

    ap = p->oper1;
    if (ap == NULL || ap->mode != am_direct || ap->offset == NULL
        || ap->offset->nodetype != en_nacon)
        return R_ALL;
    nm = ap->offset->v.sp;
    if (nm == NULL || call_basename(nm) != nm || pragma_base_of(nm) != NULL)
        return R_ALL;
    sp = gsearch(nm);
    if (sp == NULL || sp->tp == NULL || sp->storage_type == sc_library
        || (sp->tp->type != bt_func && sp->tp->type != bt_ifunc))
        return R_ALL;
    if (sp->tp->btp != NULL && (sp->tp->btp->type == bt_struct
                                || sp->tp->btp->type == bt_union))
        return R_ALL;       /* the result's address travels too */
    m = 0UL;
    n = asm_fn_regs(sp->tp, regs, 16);
    if (n > 0) {
        for (k = 0; k < n; k++)
            m |= fl_bits(regs[k]);
        return m;
    }
    if (!fn_uses_regargs(sp))
        return (sp->tp->qualifiers & QUAL_ASM) ? R_ALL : 0UL;
    if (sp->tp->lst.head == NULL)
        return R_ALL;       /* f(): arguments not declared */
    nd = 0;
    na = 0;
    for (q = sp->tp->lst.head; q != NULL; q = q->next)
        (void) ra_assign(q->tp, &nd, &na);
    if (nd > 0)
        m |= R_D(0);
    if (nd > 1)
        m |= R_D(1);
    if (na > 0)
        m |= R_A(0);
    if (na > 1)
        m |= R_A(1);
    return m;
}

/* live at a return: the result and the registers a caller keeps */
static unsigned long
fl_ret_live()
{
    unsigned long   m;

    m = R_ALL & ~R_CALL;
    if (peep_void_func())
        return m;
    m |= R_D(0);
    if (peep_ret_d0_only())
        return m;
    return R_ALL;
}

/* how an instruction uses its operands */
#define K_NONE  0       /* not known: reads everything */
#define K_MOVE  1       /* oper1 -> oper2 */
#define K_LOGIC 2       /* oper2 = oper2 op oper1, bit by bit */
#define K_ARITH 3       /* oper2 = oper2 op oper1, carries go up */
#define K_SHIFT 4       /* oper2 shifted by oper1, bits go down */
#define K_CMP   5       /* reads both */
#define K_TST   6       /* reads oper1 */
#define K_UNARY 7       /* oper1 = op oper1 */
#define K_CLR   8
#define K_SCC   9       /* oper1 = 0 or -1, a byte */
#define K_MUL   10      /* reads both, writes oper2 whole */
#define K_BIT   11      /* bset bclr bchg: one bit of oper2 */
#define K_BTST  12
#define K_LEA   13
#define K_PEA   14
#define K_CLRUP 15      /* oper1 = extension of its own low part */

static int
fl_kind(op)
    enum e_op       op;
{
    switch (op) {
    case op_move: case op_movea: case op_moveq:
        return K_MOVE;
    case op_and: case op_andi: case op_or: case op_ori:
    case op_eor: case op_eori:
        return K_LOGIC;
    case op_add: case op_adda: case op_addi: case op_addq:
    case op_sub: case op_suba: case op_subi: case op_subq:
    case op_asl: case op_lsl:
        return K_ARITH;
    case op_asr: case op_lsr: case op_rol: case op_ror:
        return K_SHIFT;
    case op_cmp: case op_cmpa: case op_cmpi: case op_cmpm:
        return K_CMP;
    case op_tst:
        return K_TST;
    case op_neg: case op_not: case op_swap:
        return K_UNARY;
    case op_ext: case op_extb:
        return K_CLRUP;
    case op_clr:
        return K_CLR;
    case op_scc: case op_scs: case op_seq: case op_sf: case op_sge:
    case op_sgt: case op_shi: case op_sle: case op_sls: case op_slt:
    case op_smi: case op_sne: case op_spl: case op_st: case op_svc:
    case op_svs:
        return K_SCC;
    case op_muls: case op_mulu:
        return K_MUL;
    case op_bset: case op_bclr: case op_bchg:
        return K_BIT;
    case op_btst:
        return K_BTST;
    case op_lea:
        return K_LEA;
    case op_pea:
        return K_PEA;
    default:
        return K_NONE;
    }
}

/* flags p sets, given its kind (those it may leave alone are not named) */
static int
fl_sets(p, kind)
    struct ocode   *p;
    int             kind;
{
    unsigned long   v;

    switch (kind) {
    case K_MOVE: case K_LOGIC: case K_SHIFT: case K_MUL:
        if (p->oper2 != NULL && p->oper2->mode == am_areg)
            return 0;
        return FL_NZVC;
    case K_ARITH:
        if (p->oper2 != NULL && p->oper2->mode == am_areg)
            return 0;
        if ((p->opcode == op_asl || p->opcode == op_lsl)
            && !(fl_imm(p->oper1, &v) && v != 0))
            return FL_NZVC;     /* a count of 0 leaves X */
        return FL_ALL;
    case K_CMP: case K_TST: case K_CLR: case K_CLRUP:
        return FL_NZVC;
    case K_UNARY:
        return p->opcode == op_neg ? FL_ALL : FL_NZVC;
    case K_BIT: case K_BTST:
        return FL_Z;
    default:
        return 0;
    }
}

/* the parts of Dr up to the highest one in m: carries only go up */
static unsigned long
fl_below(m, r)
    unsigned long   m;
    int             r;
{
    if ((m >> (16 + r)) & 1UL)
        return R_D(r);
    if ((m >> (8 + r)) & 1UL)
        return 0x0101UL << r;
    return m & (1UL << r);
}

/* from what is live after p to what is live before it */
static void
fl_step(p, pr, pf)
    struct ocode   *p;
    unsigned long  *pr;
    int            *pf;
{
    unsigned long   r, want, part, a, v;
    int             f, kind, sets, len, d, k;
    struct amode   *s, *t;

    if (is_comment(p->opcode) || p->opcode == op_label)
        return;
    if (OPT_REF(OPT_OFF_DataNear))
        *pr |= R_A(4);          /* sym(A4), printed from a plain sym */
    r = *pr;
    f = *pf;
    s = p->oper1;
    t = p->oper2;
    len = p->opcode == op_moveq ? 4 : p->length;

    if (p->opcode == op_bra)
        return;
    if (fl_is_bcc(p->opcode)) {
        *pf = f | fl_cc(p->opcode);
        return;
    }
    switch (p->opcode) {
    case op_rts:
        *pr = fl_ret_live();
        *pf = 0;
        return;
    case op_jsr: case op_bsr:
        a = fl_call_args(p);
        if (a == R_ALL)
            *pr = R_ALL;
        else
            *pr = (r & ~R_CALL) | a | fl_names(s);
        *pf = 0;
        return;
    case op_link: case op_unlk: case op_nop:
        return;     /* the frame pointer, A7: never touched here */
    case op_movem:
        if (s != NULL && s->mode == am_mask) {
            *pr = r | fl_names(s) | fl_addr(t);
            return;
        }
        if (t != NULL && t->mode == am_mask) {
            *pr = (r & ~fl_names(t)) | fl_addr(s);
            return;
        }
        *pr = R_ALL;
        *pf = FL_ALL;
        return;
    default:
        break;
    }
    if (is_fpu_op(p->opcode)) {
        a = fl_names(s) | fl_names(t);
        if (p->opcode == op_fpmove && s != NULL && s->mode == am_fpreg
            && t != NULL && t->mode == am_dreg) {
            r &= ~R_D((int) t->preg);
            a = 0UL;
        }
        *pr = r | a;
        return;
    }
    kind = fl_kind(p->opcode);
    if (kind == K_NONE || s == NULL
        || (s->mode == am_freg || s->mode == am_pair || s->mode == am_mask)
        || (t != NULL && (t->mode == am_freg || t->mode == am_pair
                          || t->mode == am_mask))) {
        *pr = R_ALL;
        *pf = FL_ALL;
        return;
    }
    sets = fl_sets(p, kind);
    if (p->opcode == op_cmp && t == NULL) {
        *pr = R_ALL;
        *pf = FL_ALL;
        return;
    }

    /* kinds with one operand */
    if (kind == K_TST) {
        *pr = r | fl_src(s, len);
        *pf = f & ~sets;
        return;
    }
    if (kind == K_PEA) {
        *pr = r | fl_addr(s);
        return;
    }
    if (kind == K_SCC || kind == K_CLR) {
        if (s->mode == am_dreg)
            r &= ~fl_part((int) s->preg, kind == K_SCC ? 1 : len);
        else
            r |= fl_addr(s);
        *pf = (f & ~sets) | (kind == K_SCC ? fl_cc(p->opcode) : 0);
        *pr = r;
        return;
    }
    if (kind == K_UNARY || kind == K_CLRUP) {
        if (s->mode != am_dreg)
            r |= fl_names(s);
        else {
            d = (int) s->preg;
            if (p->opcode == op_swap)
                part = R_D(d);
            else if (kind == K_CLRUP)
                part = p->opcode == op_extb || len == 4
                    ? R_D(d) : 0x0101UL << d;
            else
                part = fl_part(d, len);
            want = r & part;
            if (f & sets)
                want = part;
            r &= ~part;
            if (want != 0UL) {
                if (p->opcode == op_swap)
                    r |= R_D(d);
                else if (p->opcode == op_not)
                    r |= want;
                else if (p->opcode == op_neg)
                    r |= fl_below(want, d);
                else    /* ext.w and extb read a byte, ext.l a word */
                    r |= (p->opcode == op_ext && len == 4)
                        ? 0x0101UL << d : 1UL << d;
            }
        }
        *pr = r;
        *pf = f & ~sets;
        return;
    }
    if (t == NULL) {
        *pr = R_ALL;
        *pf = FL_ALL;
        return;
    }

    /* two operands */
    if (kind == K_CMP) {
        *pr = r | fl_src(s, len) | fl_src(t, len);
        *pf = f & ~sets;
        return;
    }
    if (kind == K_LEA) {
        if (t->mode == am_areg && (int) t->preg < 8)
            r &= ~R_A((int) t->preg);
        *pr = r | fl_addr(s) | fl_addr(t);
        return;
    }
    if (kind == K_BIT || kind == K_BTST) {
        r |= fl_src(s, 1);
        if (t->mode != am_dreg)
            r |= fl_names(t);
        else if (f & FL_Z) {
            d = (int) t->preg;
            if (fl_imm(s, &v))
                r |= (v & 31) < 8 ? 1UL << d
                    : (v & 31) < 16 ? 1UL << (8 + d) : 1UL << (16 + d);
            else
                r |= R_D(d);
        }
        *pr = r;
        *pf = f & ~sets;
        return;
    }
    if (t->mode != am_dreg) {
        /* to memory or an address register */
        if (t->mode == am_areg && kind == K_MOVE) {
            if ((int) t->preg < 8)
                r &= ~R_A((int) t->preg);
            r |= fl_src(s, len);
        }
        else
            r |= fl_src(s, len) | fl_names(t);
        *pr = r;
        *pf = f & ~sets;
        return;
    }
    d = (int) t->preg;
    if (kind == K_MUL) {
        r &= ~R_D(d);
        *pr = r | fl_src(s, len) | fl_part(d, len);
        *pf = f & ~sets;
        return;
    }
    part = fl_part(d, len);
    want = r & part;
    if (f & sets)
        want = part;            /* the flags come from all of it */
    r &= ~part;
    k = s->mode == am_dreg;
    r |= fl_addr(s);
    if (s->mode == am_areg)
        r |= fl_names(s);
    switch (kind) {
    case K_MOVE:
        if (k)
            r |= (want >> d) << (int) s->preg;
        break;
    case K_LOGIC:
        if (k)
            r |= ((want >> d) << (int) s->preg) | want;
        else if ((p->opcode == op_and || p->opcode == op_andi)
                 && fl_imm(s, &v)) {
            /* parts the mask clears are not read */
            if ((v & 0xFFUL) == 0UL)
                want &= ~(1UL << d);
            if ((v & 0xFF00UL) == 0UL)
                want &= ~(1UL << (8 + d));
            if ((v >> 16) == 0UL)
                want &= ~(1UL << (16 + d));
            r |= want;
        }
        else
            r |= want;
        break;
    case K_ARITH:
        want = fl_below(want, d);
        r |= want;
        if (k)
            r |= (p->opcode == op_asl || p->opcode == op_lsl)
                ? 1UL << (int) s->preg : (want >> d) << (int) s->preg;
        break;
    default:    /* K_SHIFT */
        if (want != 0UL)
            r |= part;
        if (k)
            r |= 1UL << (int) s->preg;
        break;
    }
    *pr = r;
    *pf = f & ~sets;
}

/* what is live after p, given what is live before the next instruction */
static void
fl_out(p, pr, pf)
    struct ocode   *p;
    unsigned long  *pr;
    int            *pf;
{
    struct fl_label *lp;
    int             uncond;

    uncond = p->opcode == op_bra;
    if (uncond || fl_is_bcc(p->opcode)) {
        lp = fl_target(p);
        if (lp == NULL) {
            *pr = R_ALL;
            *pf = FL_ALL;
        }
        else if (uncond) {
            *pr = lp->live;
            *pf = lp->flags;
        }
        else {
            *pr |= lp->live;
            *pf |= lp->flags;
        }
    }
}

/* fill in live and livef from last back to first (one stretch, no labels) */
static void
fl_refresh(first, last)
    struct ocode   *first, *last;
{
    struct ocode   *p;
    unsigned long   r;
    int             f;

    r = last->live;
    f = last->livef;
    for (p = last;;) {
        p->live = r;
        p->livef = (short) f;
        if (p == first)
            break;
        fl_step(p, &r, &f);
        p = p->back;
        fl_out(p, &r, &f);
    }
}

/* the whole function; 0 if it cannot be done */
static int
flow_live()
{
    struct ocode   *p;
    struct fl_label *lp;
    long            lo, hi, k;
    unsigned long   r;
    int             f, changed, n;

    lo = 0x7FFFFFFFL;
    hi = -1L;
    for (p = peep_head; p != NULL; p = p->fwd)
        if (p->opcode == op_label) {
            k = (long) p->oper1;
            if (k < lo)
                lo = k;
            if (k > hi)
                hi = k;
        }
    if (fl_tab != NULL) {
        free((char *) fl_tab);
        fl_tab = NULL;
    }
    fl_base = lo;
    fl_count = 0;
    if (hi >= 0) {
        if (hi - lo > 60000L)
            return 0;
        fl_count = hi - lo + 1;
        fl_tab = (struct fl_label *)
            malloc((unsigned) (fl_count * (long) sizeof(struct fl_label)));
        if (fl_tab == NULL)
            return 0;
        for (k = 0; k < fl_count; k++) {
            fl_tab[k].at = NULL;
            fl_tab[k].live = 0UL;
            fl_tab[k].flags = 0;
        }
        for (p = peep_head; p != NULL; p = p->fwd)
            if (p->opcode == op_label)
                fl_tab[(long) p->oper1 - fl_base].at = p;
    }
    for (n = 0; n < 60; n++) {
        changed = 0;
        r = R_ALL;
        f = FL_ALL;
        for (p = peep_tail; p != NULL; p = p->back) {
            fl_out(p, &r, &f);
            p->live = r;
            p->livef = (short) f;
            if (p->opcode == op_label) {
                lp = &fl_tab[(long) p->oper1 - fl_base];
                if (lp->live != r || lp->flags != f) {
                    lp->live = r;
                    lp->flags = f;
                    changed = 1;
                }
                continue;
            }
            fl_step(p, &r, &f);
        }
        if (!changed)
            return 1;
    }
    return 0;       /* did not settle: the sets could be short */
}

/* nothing but registers in ap, or a slot of this function's own frame */
static int
fl_quiet(ap)
    struct amode   *ap;
{
    if (ap == NULL)
        return 1;
    switch (ap->mode) {
    case am_dreg: case am_areg: case am_immed:
        return 1;
    case am_indx:
        return (int) ap->preg == 5 || (int) ap->preg == 7
            || (int) ap->preg == AREG_FRAME;
    default:
        return 0;
    }
}

/* a push or pop: PeepGen follows the stack only through plain moves */
static int
fl_stack(ap)
    struct amode   *ap;
{
    return ap != NULL && (ap->mode == am_ainc || ap->mode == am_adec)
        && (int) ap->preg == 7;
}

/* control goes somewhere else, or in: the end of a straight stretch */
static int
fl_barrier(p)
    struct ocode   *p;
{
    if (p->opcode == op_label || p->opcode == op_bra
        || fl_is_bcc(p->opcode))
        return 1;
    switch (p->opcode) {
    case op_jsr: case op_bsr: case op_rts: case op_movem: case op_link:
    case op_unlk: case op_exg:
        return 1;
    default:
        return fl_kind(p->opcode) == K_NONE && !is_fpu_op(p->opcode);
    }
}

/* registers p writes, whole registers */
static unsigned long
fl_writes(p)
    struct ocode   *p;
{
    unsigned long   m;
    struct amode   *t;
    int             kind, k;

    m = 0UL;
    for (k = 0; k < 2; k++) {
        t = k ? p->oper2 : p->oper1;
        if (t != NULL && (t->mode == am_ainc || t->mode == am_adec)
            && (int) t->preg < 8)
            m |= R_A((int) t->preg);
    }
    kind = fl_kind(p->opcode);
    switch (kind) {
    case K_CMP: case K_TST: case K_BTST: case K_PEA:
        return m;
    case K_NONE:
        return m | fl_names(p->oper1) | fl_names(p->oper2);
    case K_UNARY: case K_CLRUP: case K_CLR: case K_SCC:
        t = p->oper1;
        break;
    default:
        t = p->oper2;
        break;
    }
    if (t != NULL && (t->mode == am_dreg || t->mode == am_areg))
        m |= fl_names(t);
    return m;
}

/* does the instruction do nothing anyone sees? */
static int
fl_useless(p)
    struct ocode   *p;
{
    struct ocode   *q;
    struct amode   *t, *s;
    unsigned long   part, v, live;
    int             kind, d, len;

    kind = fl_kind(p->opcode);
    len = p->opcode == op_moveq ? 4 : p->length;
    switch (kind) {
    case K_MOVE: case K_LOGIC: case K_ARITH: case K_SHIFT: case K_LEA:
        s = p->oper1;
        t = p->oper2;
        break;
    case K_UNARY: case K_CLRUP: case K_CLR:
        s = NULL;
        t = p->oper1;
        break;
    default:
        return 0;
    }
    if (t == NULL || (p->livef & fl_sets(p, kind)))
        return 0;
    d = fl_reg(t);
    if (d < 0 || d == 15)
        return 0;
    if (kind == K_MOVE && fl_reg(s) == d
        && (len == 4 || (len == 2 && d < 8) || (len == 1 && d < 8)))
        return 1;               /* to itself */
    if (kind != K_LEA && !fl_quiet(s)) {
        /* the read may be wanted (volatile), but not of what is just stored */
        q = fl_prev(p);
        if (volatile_seen || kind != K_MOVE || q == NULL
            || q->opcode != op_move || q->length != p->length
            || (s->mode != am_ind && s->mode != am_indx)
            || !equal_address(q->oper2, s))
            return 0;
    }
    if (d >= 8)
        return !(p->live & R_A(d - 8));
    if (p->opcode == op_swap || p->opcode == op_extb)
        part = R_D(d);
    else if (p->opcode == op_ext)
        part = len == 4 ? R_D(d) : 0x0101UL << d;
    else
        part = fl_part(d, len);
    live = p->live & part;
    if (live == 0UL)
        return 1;
    if ((p->opcode == op_and || p->opcode == op_andi) && fl_imm(s, &v)) {
        /* a mask that keeps every part still read */
        if (((live >> d) & 1UL) && (v & 0xFFUL) != 0xFFUL)
            return 0;
        if (((live >> (8 + d)) & 1UL) && (v & 0xFF00UL) != 0xFF00UL)
            return 0;
        if (((live >> (16 + d)) & 1UL) && (v >> 16) != 0xFFFFUL)
            return 0;
        return 1;
    }
    if (kind == K_CLRUP) {
        /* the extended-to part is not read */
        if (p->opcode == op_ext && len == 4)
            return !(live & (1UL << (16 + d)));
        return !(live & (0x010100UL << d) & part);
    }
    return 0;
}

/*
 * move.b x,Dn / and.l #255,Dn   ->  moveq #0,Dn / move.b x,Dn
 * (and the same for a word), x not using Dn, when only Z is read after.
 */
static int
fl_zero_ext(p)
    struct ocode   *p;
{
    struct ocode   *q;
    unsigned long   v;
    int             d;

    if (p->opcode != op_move || (p->length != 1 && p->length != 2)
        || p->oper2 == NULL || p->oper2->mode != am_dreg)
        return 0;
    d = (int) p->oper2->preg;
    if (fl_names(p->oper1) & R_D(d))
        return 0;
    q = fl_next(p);
    if (q == NULL || (q->opcode != op_and && q->opcode != op_andi)
        || q->length != 4 || !fl_is(q->oper2, am_dreg, d)
        || !fl_imm(q->oper1, &v)
        || v != (p->length == 1 ? 0xFFUL : 0xFFFFUL)
        || (q->livef & ~(FL_Z | FL_X)))
        return 0;
    q->opcode = op_move;
    q->length = p->length;
    q->oper1 = p->oper1;
    p->opcode = op_moveq;
    p->length = 4;
    p->oper1 = make_immed(0L);
    fl_refresh(p, q);
    return 1;
}

/* may q read register r (0-15) where it now reads Dn in ap (oper1/2)? */
static int
fl_takes(q, first, r)
    struct ocode   *q;
    int             first;      /* 1: ap is oper1, 0: oper2 */
    int             r;
{
    if (r < 8)
        return 1;
    /* an address register: not as a byte, nor for and/or/eor/tst/shift */
    if (q->length != 4 && q->length != 2)
        return 0;
    switch (q->opcode) {
    case op_move:
        return first;
    case op_add: case op_sub: case op_adda: case op_suba:
        return first && fl_reg(q->oper2) >= 0;  /* no add.l An,mem */
    case op_cmp: case op_cmpa:
        /* oper1 is the destination: cmp.l x,Dn -> cmpa.l x,An */
        return q->length == 4 && (!first || q->oper2->mode != am_immed);
    default:
        return 0;
    }
}

/* register from becomes to in a copy of ap; both of one class */
static struct amode *
fl_rename(ap, from, to)
    struct amode   *ap;
    int             from, to;
{
    struct amode   *np;

    if (ap == NULL || ap->mode == am_mask || !(fl_names(ap) & fl_bits(from)))
        return ap;
    if (ap->mode == am_dreg || ap->mode == am_areg)
        return fl_mkreg(to);
    np = copy_addr(ap);
    if (from >= 8) {
        if ((int) ap->preg == from - 8)
            np->preg = (enum e_am) (to - 8);
        if (ap->mode == am_indx3 && (int) ap->sreg == from - 8)
            np->sreg = (enum e_am) (to - 8);
    }
    else if (ap->mode == am_indx2 && (int) ap->sreg == from)
        np->sreg = (enum e_am) to;
    return np;
}

/*
 * A value built in a scratch register and then moved to its home:
 *     move.l D5,D0 / lsr.l D2,D0 / move.l D0,D5   ->  lsr.l D2,D5
 *     moveq #0,D0 / move.b (A5),D0 / move.l D0,D2 ->  built in D2
 * p is the last move; the scratch register dies there, and between its
 * first write and p nothing else names the home.
 */
static int
fl_coalesce(p)
    struct ocode   *p;
{
    struct ocode   *q, *start;
    unsigned long   tb, vb, w;
    int             t, v, n, kind, same;

    if (p->opcode != op_move || p->length != 4)
        return 0;
    t = fl_reg(p->oper1);
    v = fl_reg(p->oper2);
    if (t < 0 || v < 0 || t == v || v == 15 || t == 15)
        return 0;
    if (t >= 8 && v < 8)
        return 0;
    tb = fl_bits(t);
    vb = fl_bits(v);
    if (p->live & tb)
        return 0;
    same = (t < 8) == (v < 8);

    /* back to the instruction that first writes t whole */
    start = NULL;
    for (q = fl_prev(p), n = 0; q != NULL && n < 24; q = fl_prev(q), n++) {
        if (fl_barrier(q))
            return 0;
        w = fl_writes(q);
        kind = fl_kind(q->opcode);
        if ((w & tb) && (kind == K_MOVE || kind == K_LEA || kind == K_CLR)
            && fl_reg(kind == K_CLR ? q->oper1 : q->oper2) == t
            && (q->opcode == op_moveq || kind == K_LEA || q->length == 4
                || (same && t < 8
                    && !(q->live & tb & ~fl_part(t, (int) q->length))))
            && !(kind != K_CLR && (fl_names(q->oper1) & tb))) {
            if (w & vb)
                return 0;       /* (Av)+ there: v changes */
            start = q;
            break;
        }
        if ((fl_names(q->oper1) | fl_names(q->oper2) | w) & vb)
            return 0;
        if (!same) {
            /* data scratch, address home: only what An can do */
            if (w & tb) {
                if (q->length != 4 || (q->livef & fl_sets(q, kind))
                    || (q->opcode != op_add && q->opcode != op_sub
                        && q->opcode != op_addq && q->opcode != op_subq)
                    || fl_reg(q->oper1) == t)
                    return 0;
            }
            else if (fl_names(q->oper1) & tb) {
                if (fl_reg(q->oper1) != t || !fl_takes(q, 1, v))
                    return 0;
                if (fl_names(q->oper2) & tb)
                    return 0;
            }
            else if (fl_names(q->oper2) & tb)
                return 0;
        }
    }
    if (start == NULL)
        return 0;
    if (!same && ((start->livef & fl_sets(start, fl_kind(start->opcode)))
                  || fl_kind(start->opcode) == K_CLR))
        return 0;
    /* a memory destination could take its address from the home register */
    if (p->livef & (v < 8 ? FL_NZVC : 0)) {
        /* the move's flags are read: keep them with a tst */
        p->opcode = op_tst;
        p->oper1 = fl_mkreg(v);
        p->oper2 = NULL;
        q = p;
    }
    else {
        q = fl_prev(p);
        q->live = p->live;
        q->livef = p->livef;
        fl_delete(p);
    }
    p = q;
    for (;;) {
        if (q == start) {
            if (fl_kind(q->opcode) == K_CLR)
                q->oper1 = fl_mkreg(v);
            else {
                q->oper2 = fl_mkreg(v);
                if (q->opcode == op_moveq && v >= 8) {
                    q->opcode = op_move;    /* movea.w extends its sign */
                    q->length = 2;
                }
            }
            break;
        }
        if (same) {
            q->oper1 = fl_rename(q->oper1, t, v);
            q->oper2 = fl_rename(q->oper2, t, v);
        }
        else {
            if (fl_reg(q->oper1) == t)
                q->oper1 = fl_mkreg(v);
            if (fl_reg(q->oper2) == t)
                q->oper2 = fl_mkreg(v);
        }
        q = fl_prev(q);
    }
    fl_refresh(start, p);
    return 1;
}

/*
 * move.l x,Dt / add.l Dv,Dt / move.l Dt,Dv  ->  add.l x,Dv
 * for and, or and add, Dt dead after.
 */
static int
fl_commute(p)
    struct ocode   *p;
{
    struct ocode   *op, *mv;
    unsigned long   k;
    int             t, v;

    if (p->opcode != op_move || p->length != 4)
        return 0;
    t = fl_reg(p->oper1);
    v = fl_reg(p->oper2);
    if (t < 0 || t > 7 || v < 0 || v == 15 || v == t || (p->live & R_D(t)))
        return 0;
    op = fl_prev(p);
    if (op == NULL || op->length != 4 || fl_reg(op->oper1) != v
        || fl_reg(op->oper2) != t || (op->opcode != op_add
            && ((op->opcode != op_and && op->opcode != op_or) || v >= 8)))
        return 0;
    mv = fl_prev(op);
    if (mv == NULL || (mv->opcode != op_move && mv->opcode != op_moveq)
        || (mv->opcode == op_move && mv->length != 4)
        || fl_reg(mv->oper2) != t || (fl_names(mv->oper1) & R_D(t))
        || fl_stack(mv->oper1)
        || (fl_writes(mv) & fl_bits(v)))
        return 0;
    if (op->opcode != op_add && fl_reg(mv->oper1) >= 8)
        return 0;               /* no and.l An */
    if (p->livef & (v >= 8 ? FL_ALL : FL_VC))
        return 0;
    op->oper1 = mv->oper1;
    op->oper2 = fl_mkreg(v);
    if (op->opcode == op_add && fl_imm(op->oper1, &k) && k >= 1UL && k <= 8UL)
        op->opcode = op_addq;
    op->live = p->live;
    op->livef = p->livef;
    fl_delete(p);
    fl_delete(mv);
    return 1;
}

/*
 * After move.l Rs,Rt read Rs instead of Rt while neither changes: the
 * move often becomes useless then (move.l A1,D0 / cmp.l D2,D0 ->
 * cmpa.l D2,A1; move.l A3,A0 / move.b D0,(A0)).
 */
static int
fl_copyprop(p)
    struct ocode   *p;
{
    struct ocode   *q, *last;
    unsigned long   sb, tb, w;
    int             s, t, n, did, one, kind;

    if (p->opcode != op_move || p->length != 4)
        return 0;
    s = fl_reg(p->oper1);
    t = fl_reg(p->oper2);
    if (s < 0 || t < 0 || s == t || t == 15 || s == 15)
        return 0;
    if ((s < 2 || s == 8 || s == 9) && t != 0 && t != 1 && t != 8 && t != 9) {
        /* a scratch register moved home: read the home register */
        n = s;
        s = t;
        t = n;
    }
    if (t >= 8 && s < 8)
        return 0;
    sb = fl_bits(s);
    tb = fl_bits(t);
    did = 0;
    last = NULL;
    for (q = fl_next(p), n = 0; q != NULL && n < 24; q = fl_next(q), n++) {
        if (fl_is_bcc(q->opcode))
            continue;           /* on, along the fall-through */
        if (fl_barrier(q))
            break;
        w = fl_writes(q);
        one = 0;
        kind = fl_kind(q->opcode);
        if ((fl_names(q->oper1) & tb) && !is_fpu_op(q->opcode)
            && kind != K_UNARY && kind != K_CLRUP && kind != K_CLR
            && kind != K_SCC
            && !(q->oper1->mode == am_ainc || q->oper1->mode == am_adec)) {
            if (fl_reg(q->oper1) == t) {
                if (kind != K_TST ? fl_takes(q, 1, s)
                    : s < 8) {
                    q->oper1 = fl_mkreg(s);
                    one = 1;
                }
            }
            else if ((s < 8) == (t < 8)) {
                q->oper1 = fl_rename(q->oper1, t, s);
                one = 1;
            }
        }
        if (q->oper2 != NULL && (fl_names(q->oper2) & tb)
            && !is_fpu_op(q->opcode)
            && !(q->oper2->mode == am_ainc || q->oper2->mode == am_adec)) {
            if (fl_reg(q->oper2) == t) {
                if ((kind == K_BTST && s < 8)
                    || (kind == K_CMP && fl_takes(q, 0, s))) {
                    q->oper2 = fl_mkreg(s);
                    one = 1;
                }
            }
            else if ((s < 8) == (t < 8)) {
                q->oper2 = fl_rename(q->oper2, t, s);
                one = 1;
            }
        }
        if (one) {
            did = 1;
            last = q;
        }
        if (w & (sb | tb))
            break;
    }
    if (!did)
        return 0;
    fl_refresh(p, last);
    return 1;
}

/* and.l #2^k,Dn, only its Z read and Dn dead  ->  btst #k,Dn */
static int
fl_btst(p)
    struct ocode   *p;
{
    unsigned long   v;
    int             k, d;

    if ((p->opcode != op_and && p->opcode != op_andi)
        || p->oper2 == NULL || p->oper2->mode != am_dreg
        || !fl_imm(p->oper1, &v) || v == 0UL || (v & (v - 1UL)) != 0UL)
        return 0;
    if (p->length == 1)
        v &= 0xFFUL;
    else if (p->length == 2)
        v &= 0xFFFFUL;
    d = (int) p->oper2->preg;
    if (v == 0UL || (p->live & fl_part(d, p->length))
        || !(p->livef & FL_Z) || (p->livef & (FL_N | FL_VC)))
        return 0;
    for (k = 0; (v >> k) != 1UL; k++)
        ;
    p->opcode = op_btst;
    p->length = 0;
    p->oper1 = make_immed((long) k);
    fl_refresh(p, p);
    return 1;
}

/*
 * neg.l Dn / add.l x,Dn / neg.l Dn   ->  sub.l x,Dn
 * move.l y,Dn / neg.l Dn / add.l x,Dn  ->  move.l x,Dn / sub.l y,Dn
 */
static int
fl_neg(p)
    struct ocode   *p;
{
    struct ocode   *ad, *ng, *mv;
    unsigned long   v;
    int             d;

    if (p->opcode != op_neg || p->length != 4 || p->oper1 == NULL
        || p->oper1->mode != am_dreg)
        return 0;
    d = (int) p->oper1->preg;
    ad = fl_next(p);
    if (ad == NULL || ad->opcode != op_add || ad->length != 4
        || !fl_is(ad->oper2, am_dreg, d) || (fl_names(ad->oper1) & R_D(d)))
        return 0;
    ng = fl_next(ad);
    if (ng != NULL && ng->opcode == op_neg && ng->length == 4
        && fl_is(ng->oper1, am_dreg, d)
        && !(ng->livef & (FL_VC | FL_X))) {
        ad->opcode = op_sub;
        ad->live = ng->live;
        ad->livef = ng->livef;
        fl_delete(ng);
        fl_refresh(p, ad);
        fl_delete(p);
        return 1;
    }
    mv = fl_prev(p);
    if (mv == NULL || mv->opcode != op_move || mv->length != 4
        || !fl_is(mv->oper2, am_dreg, d) || (fl_names(mv->oper1) & R_D(d))
        || fl_imm(ad->oper1, &v) || (ad->livef & (FL_VC | FL_X))
        || !fl_quiet(mv->oper1) || !fl_quiet(ad->oper1))
        return 0;
    ad->opcode = op_sub;
    {
        struct amode   *y;

        y = mv->oper1;
        mv->oper1 = ad->oper1;
        ad->oper1 = y;
    }
    fl_refresh(mv, ad);
    fl_delete(p);
    return 1;
}

/*
 * 1 << n:  moveq #1,Dn / asl.l Dk,Dn  ->  moveq #0,Dn / bset Dk,Dn
 * (6+2n cycles on a 68000).  Counts of 32 and more are undefined in C.
 */
static int
fl_bset(p)
    struct ocode   *p;
{
    struct ocode   *q;
    unsigned long   v;
    int             d, n;

    if ((p->opcode != op_asl && p->opcode != op_lsl) || p->length != 4
        || p->oper1 == NULL || p->oper1->mode != am_dreg
        || p->oper2 == NULL || p->oper2->mode != am_dreg || p->livef)
        return 0;
    d = (int) p->oper2->preg;
    if ((int) p->oper1->preg == d)
        return 0;
    for (q = fl_prev(p), n = 0; q != NULL && n < 6; q = fl_prev(q), n++) {
        if (fl_barrier(q))
            return 0;
        if (q->opcode == op_moveq && fl_is(q->oper2, am_dreg, d))
            break;
        if ((fl_names(q->oper1) | fl_names(q->oper2)) & R_D(d))
            return 0;
    }
    if (q == NULL || n >= 6 || !fl_imm(q->oper1, &v) || v != 1UL
        || (q->livef & FL_NZVC))
        return 0;
    q->oper1 = make_immed(0L);
    p->opcode = op_bset;
    p->length = 0;
    return 1;
}

/*
 * op M / move.l M,Dn  with Dn dead and only Z or N read: op, which wrote
 * M, has set them (subq.l #1,68(A7) / move.l 68(A7),D0 / bne).
 */
static int
fl_memtst(p)
    struct ocode   *p;
{
    struct ocode   *q;
    struct amode   *m;
    long            d;
    int             b;

    if (p->opcode == op_move && p->oper2 != NULL
        && p->oper2->mode == am_dreg) {
        if (p->live & fl_part((int) p->oper2->preg, p->length))
            return 0;
    }
    else if (p->opcode != op_tst)
        return 0;
    m = p->oper1;
    if (m == NULL || (!(m->mode == am_indx && fl_quiet(m))
                      && (volatile_seen || !fl_field(m, &b, &d)))
        || (p->livef & FL_VC))
        return 0;
    q = fl_prev(p);
    if (q == NULL || q->oper2 == NULL || q->length != p->length
        || !equal_address(q->oper2, m) || fl_barrier(q))
        return 0;
    switch (fl_kind(q->opcode)) {
    case K_MOVE: case K_LOGIC:
        break;
    case K_ARITH:
        if (q->opcode == op_asl || q->opcode == op_lsl)
            return 0;
        break;
    default:
        return 0;
    }
    q->live = p->live;
    q->livef = p->livef;
    fl_delete(p);
    return 1;
}

/* tst Dn after the instruction that set Dn and the same flags */
static int
fl_regtst(p)
    struct ocode   *p;
{
    struct ocode   *q, *z;
    unsigned long   v;
    int             d, len;

    if (p->oper1 == NULL || p->oper1->mode != am_dreg)
        return 0;
    d = (int) p->oper1->preg;
    q = fl_prev(p);
    if (q == NULL || fl_barrier(q) || !fl_is(q->oper2, am_dreg, d))
        return 0;
    len = q->opcode == op_moveq ? 4 : q->length;
    switch (fl_kind(q->opcode)) {
    case K_MOVE:
        if (len < p->length) {
            /* moveq #0,Dn / move.b x,Dn: its Z is that of all of Dn */
            z = fl_prev(q);
            if ((p->livef & (FL_N | FL_VC)) || z == NULL
                || z->opcode != op_moveq || !fl_is(z->oper2, am_dreg, d)
                || !fl_imm(z->oper1, &v) || v != 0UL)
                return 0;
        }
        else if (len != p->length)
            return 0;
        break;
    case K_LOGIC:
        if (len != p->length)
            return 0;
        break;
    case K_ARITH: case K_SHIFT:
        if (len != p->length || (p->livef & FL_VC))
            return 0;
        break;
    default:
        return 0;
    }
    q->live = p->live;
    q->livef = p->livef;
    fl_delete(p);
    return 1;
}

/* move.b (Ax)+,Dn / cmp.b (Ay)+,Dn  with Dn dead -> cmpm.b (Ay)+,(Ax)+ */
static int
fl_cmpm(p)
    struct ocode   *p;
{
    struct ocode   *q;
    int             d;

    if (p->opcode != op_move || p->oper1 == NULL
        || p->oper1->mode != am_ainc || p->oper2 == NULL
        || p->oper2->mode != am_dreg)
        return 0;
    d = (int) p->oper2->preg;
    q = fl_next(p);
    if (q == NULL || q->opcode != op_cmp || q->length != p->length
        || !fl_is(q->oper1, am_dreg, d) || q->oper2 == NULL
        || q->oper2->mode != am_ainc || q->oper2->preg == p->oper1->preg
        || (int) q->oper2->preg == 7 || (int) p->oper1->preg == 7
        || (q->live & R_D(d)))
        return 0;
    q->opcode = op_cmpm;        /* printed oper1,oper2 */
    q->oper1 = q->oper2;
    q->oper2 = p->oper1;
    fl_delete(p);
    return 1;
}

/* instructions that take (An)+ for (An) */
static int
fl_incs(q, ap)
    struct ocode   *q;
    struct amode   *ap;
{
    switch (q->opcode) {
    case op_move: case op_movea: case op_clr: case op_tst: case op_add:
    case op_adda: case op_sub: case op_suba: case op_and: case op_or:
    case op_eor: case op_addq: case op_subq: case op_neg: case op_not:
        return 1;
    case op_cmp: case op_cmpa:
        return ap == q->oper2;
    default:
        return 0;
    }
}

/*
 * p: addq #k,An.  The access of k bytes at (An) just before it, or at the
 * (At) copy of the old An after it, becomes (An)+.
 */
static int
fl_postinc(p)
    struct ocode   *p;
{
    struct ocode   *q, *mv;
    struct amode  **pp, *other;
    unsigned long   k, ab, tb;
    int             a, t, n;

    if ((p->opcode != op_addq && p->opcode != op_add && p->opcode != op_adda)
        || p->oper2 == NULL || p->oper2->mode != am_areg
        || !fl_imm(p->oper1, &k) || (k != 1UL && k != 2UL && k != 4UL))
        return 0;
    a = (int) p->oper2->preg;
    if (a >= 7)
        return 0;
    ab = R_A(a);

    /* op (An) / ... / addq #k,An */
    for (q = fl_prev(p), n = 0; q != NULL && n < 8; q = fl_prev(q), n++) {
        if (fl_barrier(q))
            break;
        if (!((fl_names(q->oper1) | fl_names(q->oper2)) & ab))
            continue;
        if (fl_is(q->oper1, am_ind, a)) {
            pp = &q->oper1;
            other = q->oper2;
        }
        else if (fl_is(q->oper2, am_ind, a)) {
            pp = &q->oper2;
            other = q->oper1;
        }
        else
            break;
        if ((fl_names(other) & ab) || (long) q->length != (long) k
            || !fl_incs(q, *pp))
            break;
        *pp = copy_addr(*pp);
        (*pp)->mode = am_ainc;
        fl_delete(p);
        return 1;
    }

    /* move.l An,At / addq #k,An / ... / op (At) */
    mv = fl_prev(p);
    if (mv == NULL || mv->opcode != op_move || mv->length != 4
        || !fl_is(mv->oper1, am_areg, a) || fl_reg(mv->oper2) < 8
        || fl_reg(mv->oper2) >= 15)
        return 0;
    t = (int) mv->oper2->preg;
    if (t == a)
        return 0;
    tb = R_A(t);
    for (q = fl_next(p), n = 0; q != NULL && n < 12; q = fl_next(q), n++) {
        if (fl_barrier(q))
            return 0;
        if ((fl_names(q->oper1) | fl_names(q->oper2)) & (ab | tb))
            break;
    }
    if (q == NULL || n >= 12
        || ((fl_names(q->oper1) | fl_names(q->oper2)) & ab)
        || (q->live & tb) || (long) q->length != (long) k)
        return 0;
    if (fl_is(q->oper1, am_ind, t)) {
        pp = &q->oper1;
        other = q->oper2;
    }
    else if (fl_is(q->oper2, am_ind, t)) {
        pp = &q->oper2;
        other = q->oper1;
    }
    else
        return 0;
    if ((fl_names(other) & tb) || !fl_incs(q, *pp))
        return 0;
    *pp = copy_addr(*pp);
    (*pp)->mode = am_ainc;
    (*pp)->preg = (enum e_am) a;
    fl_delete(mv);
    fl_delete(p);
    return 1;
}

/* an address displacement: 0 for (An), else its integer; 0 if not one */
static int
fl_disp(ap, pd)
    struct amode   *ap;
    long           *pd;
{
    unsigned long   v;

    *pd = 0L;
    if (ap->mode == am_ind || ap->offset == NULL)
        return 1;
    if (ap->offset->nodetype != en_icon)
        return 0;
    v = (unsigned long) ap->offset->v.i & 0xFFFFFFFFUL;
    *pd = (v & 0x80000000UL) ? -(long) (~v & 0xFFFFFFFFUL) - 1L : (long) v;
    return 1;
}

/* p is add or subtract of a small constant to a register: that constant */
static int
fl_addk(p, pk)
    struct ocode   *p;
    long           *pk;
{
    unsigned long   v;

    if (p->oper2 == NULL || !fl_imm(p->oper1, &v)
        || (v > 0x7FFFUL && v < 0xFFFF8001UL))
        return 0;
    *pk = v > 0x7FFFUL ? -(long) (~v & 0xFFFFFFFFUL) - 1L : (long) v;
    switch (p->opcode) {
    case op_add: case op_addq: case op_adda: case op_addi:
        return 1;
    case op_sub: case op_subq: case op_suba: case op_subi:
        *pk = -*pk;
        return 1;
    default:
        return 0;
    }
}

/* subq.l #1,Dt / op d(An,Dt.l)  with Dt dead after  ->  op d-1(An,Dt.l) */
static int
fl_index(p)
    struct ocode   *p;
{
    struct ocode   *q;
    struct amode  **pp, *other;
    long            k, disp;
    int             d, n;

    if (p->length != 4 || p->oper2 == NULL || p->oper2->mode != am_dreg
        || p->livef || !fl_addk(p, &k))
        return 0;
    d = (int) p->oper2->preg;
    for (q = fl_next(p), n = 0; q != NULL && n < 8; q = fl_next(q), n++) {
        if (fl_barrier(q))
            return 0;
        if ((fl_names(q->oper1) | fl_names(q->oper2)) & R_D(d))
            break;
    }
    if (q == NULL || n >= 8)
        return 0;
    if (q->oper1 != NULL && q->oper1->mode == am_indx2
        && (int) q->oper1->sreg == d) {
        pp = &q->oper1;
        other = q->oper2;
        /* the destination may be Dt itself, written whole or in part */
        if (fl_reg(other) == d ? fl_kind(q->opcode) != K_MOVE
            : (fl_names(other) & R_D(d)) != 0UL)
            return 0;
        if (fl_reg(other) == d) {
            if ((q->live & R_D(d)) & ~fl_part(d, q->length))
                return 0;
        }
        else if (q->live & R_D(d))
            return 0;
    }
    else if (q->oper2 != NULL && q->oper2->mode == am_indx2
             && (int) q->oper2->sreg == d) {
        pp = &q->oper2;
        if ((fl_names(q->oper1) & R_D(d)) || (q->live & R_D(d)))
            return 0;
    }
    else
        return 0;
    if ((int) (*pp)->preg > 7 || !fl_disp(*pp, &disp))
        return 0;
    disp += k * (1L << (int) (*pp)->scale);
    if (disp < -128L || disp > 127L)
        return 0;
    *pp = copy_addr(*pp);
    (*pp)->offset = makenode(en_icon, disp, NULL);
    fl_delete(p);
    return 1;
}

/* the condition that holds when the operands of cmp are exchanged */
static enum e_op
fl_swapped(op)
    enum e_op       op;
{
    switch (op) {
    case op_beq: case op_bne: case op_seq: case op_sne:
        return op;
    case op_bhi: return op_bcs;
    case op_bcs: return op_bhi;
    case op_bls: return op_bcc;
    case op_bcc: return op_bls;
    case op_bgt: return op_blt;
    case op_blt: return op_bgt;
    case op_ble: return op_bge;
    case op_bge: return op_ble;
    case op_shi: return op_scs;
    case op_scs: return op_shi;
    case op_sls: return op_scc;
    case op_scc: return op_sls;
    case op_sgt: return op_slt;
    case op_slt: return op_sgt;
    case op_sle: return op_sge;
    case op_sge: return op_sle;
    default:
        return op_nop;
    }
}

/*
 * move.b x,Dt / cmp.b Dn,Dt  with Dt dead after  ->  cmp.b x,Dn, the
 * condition that reads the flags turned round.
 */
static int
fl_revcmp(p)
    struct ocode   *p;
{
    struct ocode   *q, *r;
    enum e_op       op;
    int             t, y;

    if (p->opcode != op_move || p->oper1 == NULL || p->oper2 == NULL
        || p->oper2->mode != am_dreg || p->oper1->mode == am_immed
        || fl_reg(p->oper1) >= 0 || fl_stack(p->oper1))
        return 0;
    t = (int) p->oper2->preg;
    q = fl_next(p);
    if (q == NULL || q->opcode != op_cmp || q->length != p->length
        || !fl_is(q->oper1, am_dreg, t) || (y = fl_reg(q->oper2)) < 0
        || y == t || y == 15 || (y >= 8 && q->length != 4)
        || (q->live & R_D(t)) || (fl_writes(p) & fl_bits(y)))
        return 0;
    if (q->livef & ~FL_Z) {
        r = fl_next(q);
        if (r == NULL || r->livef != 0
            || (!fl_is_bcc(r->opcode) && fl_kind(r->opcode) != K_SCC)
            || (op = fl_swapped(r->opcode)) == op_nop)
            return 0;
        r->opcode = op;
        fl_refresh(q, r);
    }
    q->oper1 = q->oper2;
    q->oper2 = p->oper1;
    fl_delete(p);
    return 1;
}

/*
 * asl.l #2,Dt / add.l x,Dt / move.l Dt,An  with Dt dead after
 *   ->  move.l x,An / lea 0(An,Dt.l*4),An   (68020)
 */
static int
fl_lea(p)
    struct ocode   *p;
{
    struct ocode   *ad, *sh;
    struct amode   *ap;
    unsigned long   k;
    int             t, base;

    if (OPT_REF(OPT_OFF_Cpu020) < 68020 || p->opcode != op_move
        || p->length != 4 || p->oper1 == NULL || p->oper1->mode != am_dreg
        || fl_reg(p->oper2) < 8 || fl_reg(p->oper2) == 15)
        return 0;
    t = (int) p->oper1->preg;
    if (p->live & R_D(t))
        return 0;
    ad = fl_prev(p);
    if (ad == NULL || ad->opcode != op_add || ad->length != 4
        || !fl_is(ad->oper2, am_dreg, t) || (fl_names(ad->oper1) & R_D(t))
        || ad->livef || ad->oper1->mode == am_immed
        || ad->oper1->mode == am_ainc)
        return 0;
    sh = fl_prev(ad);
    if (sh == NULL || (sh->opcode != op_asl && sh->opcode != op_lsl)
        || sh->length != 4 || !fl_is(sh->oper2, am_dreg, t)
        || !fl_imm(sh->oper1, &k) || k < 1UL || k > 3UL || sh->livef)
        return 0;
    base = fl_reg(ad->oper1);
    ap = copy_addr(p->oper2);
    ap->mode = am_indx2;
    ap->sreg = (enum e_am) t;
    ap->scale = (int) k;
    ap->offset = makenode(en_icon, 0L, NULL);
    if (base >= 8) {
        ap->preg = (enum e_am) (base - 8);
        fl_delete(sh);
        sh = ad;
    }
    else {
        sh->opcode = op_move;
        sh->oper1 = ad->oper1;
        sh->oper2 = copy_addr(p->oper2);
    }
    ad->opcode = op_lea;
    ad->length = 0;
    ad->oper1 = ap;
    ad->oper2 = p->oper2;
    ad->live = p->live;
    ad->livef = p->livef;
    fl_delete(p);
    fl_refresh(sh, ad);
    return 1;
}

/* asl.l #2,Dt / add.l Dt,An  with Dt dead after -> lea 0(An,Dt.l*4),An */
static int
fl_lea2(p)
    struct ocode   *p;
{
    struct ocode   *sh;
    struct amode   *ap;
    unsigned long   k;
    int             t;

    if (OPT_REF(OPT_OFF_Cpu020) < 68020
        || (p->opcode != op_add && p->opcode != op_adda) || p->length != 4
        || p->oper1 == NULL || p->oper1->mode != am_dreg
        || fl_reg(p->oper2) < 8 || fl_reg(p->oper2) == 15)
        return 0;
    t = (int) p->oper1->preg;
    if (p->live & R_D(t))
        return 0;
    sh = fl_prev(p);
    if (sh == NULL || (sh->opcode != op_asl && sh->opcode != op_lsl)
        || sh->length != 4 || !fl_is(sh->oper2, am_dreg, t)
        || !fl_imm(sh->oper1, &k) || k < 1UL || k > 3UL || sh->livef)
        return 0;
    ap = copy_addr(p->oper2);
    ap->mode = am_indx2;
    ap->sreg = (enum e_am) t;
    ap->scale = (int) k;
    ap->offset = makenode(en_icon, 0L, NULL);
    p->opcode = op_lea;
    p->length = 0;
    p->oper1 = ap;
    fl_delete(sh);
    return 1;
}

/*
 * addq #1,An / op (An) / ... / addq #1,An: the first add joins the
 * second, op reading 1(An), when An is not wanted on the ways out between.
 */
static int
fl_sinkadd(p)
    struct ocode   *p;
{
    struct ocode   *q;
    struct fl_label *lp;
    struct amode  **pp;
    unsigned long   ab;
    long            k, j, disp;
    int             a, n, m, pass, grown;

    if (p->oper2 == NULL || p->oper2->mode != am_areg
        || (int) p->oper2->preg >= 7 || !fl_addk(p, &k) || k == 0)
        return 0;
    a = (int) p->oper2->preg;
    ab = R_A(a);
    for (pass = 0; pass < 2; pass++) {
        grown = 0;
        for (q = fl_next(p), n = 0; q != NULL && n < 24;
             q = fl_next(q), n++) {
            if (fl_is_bcc(q->opcode)) {
                lp = fl_target(q);
                if (lp == NULL || (lp->live & ab))
                    return 0;
                continue;
            }
            if (fl_barrier(q))
                return 0;
            if (fl_reg(q->oper2) == 8 + a) {
                if (!fl_addk(q, &j) || k + j > 0x7FFFL || k + j < -0x7FFFL)
                    return 0;
                break;
            }
            for (m = 0; m < 2; m++) {
                pp = m ? &q->oper2 : &q->oper1;
                if (!(fl_names(*pp) & ab))
                    continue;
                if (((*pp)->mode != am_ind && (*pp)->mode != am_indx)
                    || !fl_disp(*pp, &disp) || disp + k > 0x7FFFL
                    || disp + k < -0x7FFFL)
                    return 0;
                if ((*pp)->mode == am_ind && ++grown > 1)
                    return 0;
                if (pass == 0)
                    continue;
                *pp = copy_addr(*pp);
                if (disp + k == 0L)
                    (*pp)->mode = am_ind;
                else {
                    (*pp)->mode = am_indx;
                    (*pp)->offset = makenode(en_icon, disp + k, NULL);
                }
            }
        }
        if (q == NULL || n >= 24)
            return 0;
    }
    j += k;
    if (j == 0L)
        fl_delete(q);
    else {
        q->opcode = j > 0L ? (j <= 8L ? op_addq : op_add)
            : (j >= -8L ? op_subq : op_sub);
        q->length = j > 8L || j < -8L ? 4 : q->length;
        q->oper1 = make_immed(j > 0L ? j : -j);
    }
    fl_delete(p);
    return 1;
}

/*
 *     move.l Dv,Dt / lsr.l #8,Dt / ... eor.l Dv,D1 ... / eor.l D1,Dt
 *     move.l Dt,Dv
 * The copy is only there because the old Dv is read once more: make it
 * after that read, and fl_coalesce works in Dv alone (CRC loops).  When
 * the statement before left the same value in Dt (move.l Dt,Dv), the copy
 * was dropped as known; it is made again after the read.
 */
static int
fl_latecopy(p)
    struct ocode   *p;
{
    struct ocode   *q, *mv, *end, *use, *before, *np;
    unsigned long   tb, vb, names;
    int             t, v, n, rev;

    if (p->opcode != op_move || p->length != 4)
        return 0;
    t = fl_reg(p->oper1);
    v = fl_reg(p->oper2);
    if (t < 0 || t > 7 || v < 0 || v > 7 || t == v || (p->live & R_D(t)))
        return 0;
    tb = R_D(t);
    vb = R_D(v);
    use = NULL;
    mv = NULL;
    rev = 0;
    for (q = fl_prev(p), n = 0; q != NULL && n < 24; q = fl_prev(q), n++) {
        if (fl_barrier(q))
            return 0;
        if (q->opcode == op_move && q->length == 4
            && fl_reg(q->oper2) == t && fl_reg(q->oper1) == v) {
            mv = q;
            break;
        }
        if (q->opcode == op_move && q->length == 4
            && fl_reg(q->oper2) == v && fl_reg(q->oper1) == t) {
            mv = q;
            rev = 1;
            break;
        }
        if (fl_writes(q) & vb)
            return 0;
        if (use == NULL && ((fl_names(q->oper1) | fl_names(q->oper2)) & vb))
            use = q;
    }
    if (mv == NULL || use == NULL || use->livef || (!rev && mv->livef))
        return 0;
    /* the operations on Dt that follow the copy move with it */
    end = mv;
    for (q = mv->fwd; q != NULL && q != use; q = q->fwd) {
        if (fl_reg(q->oper2) != t || q->oper1 == NULL
            || q->oper1->mode != am_immed || q->livef || is_comment(q->opcode))
            break;
        end = q;
    }
    if (rev && end == mv)
        return 0;               /* nothing changes Dt: no copy needed */
    for (;; q = q->fwd) {
        if (q == NULL)
            return 0;
        if (!is_comment(q->opcode)) {
            names = fl_names(q->oper1) | fl_names(q->oper2);
            if (names & tb)
                return 0;
        }
        if (q == use)
            break;
    }
    if (mv->back == NULL)
        return 0;
    if (rev) {
        np = (struct ocode *) xalloc(sizeof(struct ocode));
        np->opcode = op_move;
        np->length = 4;
        np->oper1 = fl_mkreg(v);
        np->oper2 = fl_mkreg(t);
        np->back = mv;
        np->fwd = mv->fwd;
        mv->fwd->back = np;
        mv->fwd = np;
        mv = np;
    }
    before = mv->back;
    /* unlink mv..end, put it after use */
    before->fwd = end->fwd;
    end->fwd->back = before;
    end->fwd = use->fwd;
    if (use->fwd != NULL)
        use->fwd->back = end;
    use->fwd = mv;
    mv->back = use;
    fl_refresh(rev ? before : before->fwd, p);
    return 1;
}

/* how often lab is named in an operand's expression */
static int
fl_labrefs(ep, lab, depth)
    struct enode   *ep;
    long            lab;
    int             depth;
{
    if (ep == NULL || depth > 6)
        return 0;
    if (ep->nodetype == en_labcon)
        return ep->v.i == lab;
    if (ep->nodetype == en_add || ep->nodetype == en_sub)
        return fl_labrefs(ep->v.p[0], lab, depth + 1)
            + fl_labrefs(ep->v.p[1], lab, depth + 1);
    return 0;
}

static int
fl_refs(lab)
    long            lab;
{
    struct ocode   *p;
    struct amode   *ap;
    int             n, k;

    n = 0;
    for (p = peep_head; p != NULL; p = p->fwd) {
        if (p->opcode == op_label || is_comment(p->opcode))
            continue;
        for (k = 0; k < 2; k++) {
            ap = k ? p->oper2 : p->oper1;
            if (ap == NULL)
                continue;
            switch (ap->mode) {
            case am_direct: case am_immed: case am_indx: case am_indx2:
            case am_indx3: case am_xpc:
                n += fl_labrefs(ap->offset, lab, 0);
                break;
            default:
                break;
            }
        }
    }
    return n;
}

/* a new addq/subq #k,An after at (before it if at is a label's place) */
static void
fl_insadd(at, k, a)
    struct ocode   *at;     /* the new one follows this */
    long            k;
    int             a;
{
    struct ocode   *np;

    np = (struct ocode *) xalloc(sizeof(struct ocode));
    np->opcode = k > 0L ? op_addq : op_subq;
    np->length = 2;
    np->oper1 = make_immed(k > 0L ? k : -k);
    np->oper2 = makeareg((enum e_am) a);
    np->back = at;
    np->fwd = at->fwd;
    if (at->fwd != NULL)
        at->fwd->back = np;
    else
        peep_tail = np;
    at->fwd = np;
}

/*
 * while (*++p == *++q && ...) :  a loop of one block that only steps An
 * and then reads (An) keeps An one step ahead instead, and the steps
 * become (An)+.  An is stepped once before the loop and, if still wanted,
 * back after it.  A final compare of An with a limit goes from < to <=.
 * An exit between the steps must lead to the end of the loop.
 */
static int
fl_preinc(lab)
    struct ocode   *lab;
{
    struct ocode   *p, *q, *end, *pend, *cmp, *out;
    struct fl_label *lp, *ex;
    unsigned long   ab, live;
    long            k, step;
    int             a, n, exits, sites, did, ok;

    p = fl_prev(lab);
    if (p == NULL || p->opcode == op_bra || p->opcode == op_jmp
        || p->opcode == op_rts || p->opcode == op_dc)
        return 0;
    ex = NULL;
    exits = 0;
    end = NULL;
    for (p = fl_next(lab), n = 0; p != NULL && n < 100; p = fl_next(p), n++) {
        if (fl_is_bcc(p->opcode)) {
            lp = fl_target(p);
            if (lp == NULL)
                return 0;
            if (lp->at == lab) {
                end = p;
                break;
            }
            if (ex != NULL && lp != ex)
                return 0;
            ex = lp;
            exits++;
            continue;
        }
        if (fl_barrier(p))
            return 0;
    }
    if (end == NULL || fl_refs((long) lab->oper1) != 1)
        return 0;
    out = end;
    live = 0UL;
    if (ex != NULL) {
        out = fl_next(end);
        if (out == NULL || out != ex->at
            || fl_refs((long) out->oper1) != exits)
            return 0;
        live = ex->live;
    }
    else if ((p = fl_next(end)) != NULL) {
        /* what is live falling out of the loop */
        int             f;

        live = p->live;
        f = p->livef;
        if (p->opcode == op_label && (lp = &fl_tab[(long) p->oper1 - fl_base])
            != NULL)
            live = lp->live;
        else
            fl_step(p, &live, &f);
    }
    did = 0;
    for (a = 0; a < 7; a++) {
        ab = R_A(a);
        step = 0L;
        sites = 0;
        pend = NULL;
        cmp = NULL;
        ok = 1;
        for (p = fl_next(lab); ok; p = fl_next(p)) {
            if (p == end) {
                if (pend != NULL)
                    ok = 0;
                break;
            }
            if (fl_is_bcc(p->opcode)) {
                if (pend != NULL)
                    ok = 0;
                continue;
            }
            if (!((fl_names(p->oper1) | fl_names(p->oper2)) & ab))
                continue;
            if (cmp != NULL)
                ok = 0;
            else if (pend == NULL && fl_is(p->oper2, am_areg, a)
                     && fl_addk(p, &k) && (k == 1L || k == 2L || k == 4L)
                     && (step == 0L || step == k)) {
                step = k;
                pend = p;
            }
            else if (pend != NULL && (long) p->length == step
                     && ((fl_is(p->oper1, am_ind, a) && fl_incs(p, p->oper1)
                          && !(fl_names(p->oper2) & ab))
                         || (fl_is(p->oper2, am_ind, a)
                             && fl_incs(p, p->oper2)
                             && !(fl_names(p->oper1) & ab)))) {
                pend = NULL;
                sites++;
            }
            else if (pend == NULL && step == 1L
                     && (p->opcode == op_cmp || p->opcode == op_cmpa)
                     && p->length == 4 && fl_is(p->oper1, am_areg, a)
                     && !(fl_names(p->oper2) & ab) && fl_next(p) == end
                     && (end->opcode == op_bcs || end->opcode == op_bcc)
                     && end->livef == 0)
                cmp = p;
            else
                ok = 0;
        }
        if (!ok || sites == 0)
            continue;
        for (p = fl_next(lab); p != end; p = q) {
            q = fl_next(p);
            if (fl_is_bcc(p->opcode)
                || !((fl_names(p->oper1) | fl_names(p->oper2)) & ab)
                || p == cmp)
                continue;
            if (fl_is(p->oper2, am_areg, a)) {
                fl_delete(p);
                continue;
            }
            if (fl_is(p->oper1, am_ind, a)) {
                p->oper1 = copy_addr(p->oper1);
                p->oper1->mode = am_ainc;
            }
            else {
                p->oper2 = copy_addr(p->oper2);
                p->oper2->mode = am_ainc;
            }
        }
        if (cmp != NULL)
            end->opcode = end->opcode == op_bcs ? op_bls : op_bhi;
        fl_insadd(lab->back, step, a);
        if (live & ab)
            fl_insadd(out, -step, a);
        did = 1;
    }
    return did;
}

/*
 * Memory values.  Both passes below follow a straight stretch of code (a
 * conditional branch out of it is passed, a label, call or unknown
 * instruction ends it) and treat only longs at d(An).  Neither runs once
 * the file has touched a volatile object.
 *
 * A word stored through another pointer is taken not to change a long, as
 * C's aliasing rules (and SAS/C, without its ALIAS option) allow.  Not so
 * for bytes, for the (An)+ stores of struct copies, in a file that uses a
 * union of 4 bytes or more, or with -alias.
 */

/* the memory operand p changes, NULL if none; *all: could be anything */
static struct amode *
fl_memdst(p, all)
    struct ocode   *p;
    int            *all;
{
    struct amode   *t;

    *all = 0;
    switch (fl_kind(p->opcode)) {
    case K_CMP: case K_TST: case K_BTST: case K_LEA: case K_PEA:
        return NULL;
    case K_UNARY: case K_CLRUP: case K_CLR: case K_SCC:
        t = p->oper1;
        break;
    case K_NONE:
        *all = 1;
        return NULL;
    default:
        t = p->oper2;
        break;
    }
    if (t == NULL || t->mode == am_dreg || t->mode == am_areg)
        return NULL;
    if (t->mode == am_adec && (int) t->preg == 7)
        return NULL;            /* a push: below everything */
    return t;
}

/* a word store that no long can depend on */
static int
fl_wordstore(p, t)
    struct ocode   *p;
    struct amode   *t;
{
    if (alias_any || union_seen || p->opcode != op_move || p->length != 2
        || p->oper1->mode == am_ainc || p->oper1->mode == am_adec)
        return 0;
    return t->mode == am_ind || t->mode == am_indx || t->mode == am_indx2
        || t->mode == am_indx3 || t->mode == am_direct;
}

/* ap is d(An), n < 7 */
static int
fl_field(ap, pb, pd)
    struct amode   *ap;
    int            *pb;
    long           *pd;
{
    if (ap == NULL || (ap->mode != am_ind && ap->mode != am_indx)
        || (int) ap->preg > 6 || !fl_disp(ap, pd))
        return 0;
    *pb = (int) ap->preg;
    return 1;
}

static int
fl_isfield(ap, b, d)
    struct amode   *ap;
    int             b;
    long            d;
{
    int             b2;
    long            d2;

    return fl_field(ap, &b2, &d2) && b2 == b && d2 == d;
}

#define VN_EXPR 64
#define VN_MEM  32

static int      vn_next, vn_reg[16];
static int      vn_eop[VN_EXPR], vn_ea[VN_EXPR], vn_eb[VN_EXPR];
static int      vn_ev[VN_EXPR], vn_en;
static int      vn_mb[VN_MEM], vn_mv[VN_MEM], vn_mn;
static long     vn_md[VN_MEM];

static void
vn_reset()
{
    int             k;

    for (k = 0; k < 16; k++)
        vn_reg[k] = ++vn_next;
    for (k = 0; k < VN_EXPR; k++)
        vn_ev[k] = 0;
    for (k = 0; k < VN_MEM; k++)
        vn_mv[k] = 0;
    vn_en = vn_mn = 0;
}

/* the number of the value a op b; a constant is op 0 with its halves */
static int
vn_expr(op, a, b)
    int             op, a, b;
{
    int             k;

    for (k = 0; k < VN_EXPR; k++)
        if (vn_ev[k] != 0 && vn_eop[k] == op && vn_ea[k] == a
            && vn_eb[k] == b)
            return vn_ev[k];
    k = vn_en;
    vn_en = (vn_en + 1) % VN_EXPR;
    vn_eop[k] = op;
    vn_ea[k] = a;
    vn_eb[k] = b;
    return vn_ev[k] = ++vn_next;
}

static void
vn_memset(b, d, v)
    int             b;
    long            d;
    int             v;
{
    vn_mb[vn_mn] = b;
    vn_md[vn_mn] = d;
    vn_mv[vn_mn] = v;
    vn_mn = (vn_mn + 1) % VN_MEM;
}

/* the value of a long source operand */
static int
vn_value(ap)
    struct amode   *ap;
{
    unsigned long   v;
    long            d;
    int             b, k;

    k = fl_reg(ap);
    if (k >= 0)
        return vn_reg[k];
    if (fl_imm(ap, &v))
        return vn_expr(0, (int) ((v >> 16) & 0xFFFFUL), (int) (v & 0xFFFFUL));
    if (!fl_field(ap, &b, &d))
        return ++vn_next;
    b = vn_reg[8 + b];
    for (k = 0; k < VN_MEM; k++)
        if (vn_mv[k] != 0 && vn_mb[k] == b && vn_md[k] == d)
            return vn_mv[k];
    vn_memset(b, d, ++vn_next);
    return vn_next;
}

/* forget the longs p's store may change */
static void
vn_store(p)
    struct ocode   *p;
{
    struct amode   *t;
    long            d;
    int             b, k, all, word;

    t = fl_memdst(p, &all);
    if (t == NULL && !all)
        return;
    word = t != NULL && fl_wordstore(p, t);
    if (t == NULL || !fl_field(t, &b, &d))
        b = -1;
    else
        b = vn_reg[8 + b];
    for (k = 0; k < VN_MEM; k++) {
        if (vn_mv[k] == 0)
            continue;
        if (b >= 0 && vn_mb[k] == b) {
            if (d >= vn_md[k] + 4L || vn_md[k] >= d + (long) p->length)
                continue;
        }
        else if (word)
            continue;
        vn_mv[k] = 0;
    }
}

/*
 * A register given, step by step, the value it had before the first step:
 *     move.l 66(A2),A0 / add.l D0,A0 / move.w (A0),(A1) / ... /
 *     move.l 66(A2),A0 / move.l 70(A2),D1 / add.l D1,D1 / add.l D1,A0
 * The second group goes when D0 was twice the value of 70(A2).
 */
int
flow_same()
{
    struct ocode   *p, *q, *nx, *start[16];
    int             was[16];
    int             kind, k, d, v, did, ok;
    unsigned long   names, w;

    if (volatile_seen)
        return 0;
    if (!flow_live())
        return 0;
    did = 0;
    vn_next = 0;
    vn_reset();
    for (k = 0; k < 16; k++)
        start[k] = NULL;
    for (p = peep_head; p != NULL; p = nx) {
        nx = p->fwd;
        if (is_comment(p->opcode))
            continue;
        if (fl_is_bcc(p->opcode)) {
            for (k = 0; k < 16; k++)
                start[k] = NULL;
            continue;
        }
        if (fl_barrier(p) || is_fpu_op(p->opcode)) {
            vn_reset();
            for (k = 0; k < 16; k++)
                start[k] = NULL;
            continue;
        }
        kind = fl_kind(p->opcode);
        d = -1;
        v = 0;
        if (kind == K_MOVE || kind == K_ARITH || kind == K_LOGIC
            || kind == K_SHIFT)
            d = fl_reg(p->oper2);
        if (d == 15 || (p->length != 4 && p->opcode != op_moveq
                        && !(d >= 8 && (p->opcode == op_addq
                                        || p->opcode == op_subq))))
            d = -1;
        /* whoever reads a register part way needs its steps */
        names = fl_names(p->oper1);
        if (d < 0)
            names |= fl_names(p->oper2);
        for (k = 0; k < 16; k++)
            if ((names & fl_bits(k)) && k != d)
                start[k] = NULL;
        if (d >= 0) {
            v = vn_value(p->oper1);
            if (kind != K_MOVE) {
                k = (int) p->opcode;
                switch (p->opcode) {
                case op_addq: case op_adda: case op_addi:
                    k = (int) op_add;
                    break;
                case op_subq: case op_suba: case op_subi:
                    k = (int) op_sub;
                    break;
                case op_andi:
                    k = (int) op_and;
                    break;
                case op_ori:
                    k = (int) op_or;
                    break;
                case op_eori:
                    k = (int) op_eor;
                    break;
                default:
                    break;
                }
                if ((k == (int) op_add || k == (int) op_and
                     || k == (int) op_or || k == (int) op_eor)
                    && v < vn_reg[d])
                    v = vn_expr(k, v, vn_reg[d]);
                else if (k == (int) op_add || k == (int) op_and
                         || k == (int) op_or || k == (int) op_eor)
                    v = vn_expr(k, vn_reg[d], v);
                else
                    v = vn_expr(k + 1000, vn_reg[d], v);
                if (fl_reg(p->oper1) != d && (names & fl_bits(d)))
                    start[d] = NULL;    /* add.l 4(A0),A0 */
            }
            else {
                was[d] = vn_reg[d];
                start[d] = p;
            }
        }
        else {
            v = 0;
            if (p->opcode == op_move && p->length == 4)
                v = vn_value(p->oper1);
            vn_store(p);
            if (v != 0) {
                long            disp;
                int             b;

                if (fl_field(p->oper2, &b, &disp))
                    vn_memset(vn_reg[8 + b], disp, v);
            }
        }
        w = fl_writes(p);
        for (k = 0; k < 16; k++)
            if ((w & fl_bits(k)) && k != d) {
                vn_reg[k] = ++vn_next;
                start[k] = NULL;
            }
        if (d < 0)
            continue;
        vn_reg[d] = v;
        if (start[d] == NULL || was[d] != v)
            continue;
        ok = 1;
        for (q = start[d];; q = q->fwd) {
            if (!is_comment(q->opcode) && fl_reg(q->oper2) == d
                && ((q->livef & fl_sets(q, fl_kind(q->opcode)))
                    || q->oper1->mode == am_ainc
                    || q->oper1->mode == am_adec))
                ok = 0;
            if (q == p)
                break;
        }
        if (ok) {
            struct ocode   *n2;

            for (q = start[d]; q != nx; q = n2) {
                n2 = q->fwd;
                if (!is_comment(q->opcode) && fl_reg(q->oper2) == d)
                    fl_delete(q);
            }
            did = 1;
        }
        start[d] = NULL;
    }
    return did;
}

/* registers the function saves at its start and so may use */
static unsigned long
fl_saved()
{
    struct ocode   *p;

    for (p = peep_head; p != NULL; p = p->fwd) {
        if (is_comment(p->opcode))
            continue;
        if (p->opcode == op_movem && p->oper1 != NULL
            && p->oper1->mode == am_mask && p->oper2 != NULL
            && p->oper2->mode == am_adec && (int) p->oper2->preg == 7)
            return fl_names(p->oper1);
        if (p->opcode != op_link && fl_barrier(p))
            break;
    }
    return 0UL;
}

/* p reads the long d(Ab) and could read a register: 1 oper1, 2 oper2 */
static int
fl_reads(p, b, d, pdreg)
    struct ocode   *p;
    int             b;
    long            d;
    int            *pdreg;      /* set if only a data register will do */
{
    int             kind;

    if (p->length != 4)
        return 0;
    kind = fl_kind(p->opcode);
    if (fl_isfield(p->oper1, b, d)) {
        switch (kind) {
        case K_MOVE:
            return p->oper2 != NULL && !fl_isfield(p->oper2, b, d);
        case K_ARITH: case K_LOGIC:
            if (p->opcode == op_asl || p->opcode == op_lsl
                || fl_reg(p->oper2) < 0)
                return 0;
            if (kind == K_LOGIC)
                *pdreg = 1;
            return 1;
        case K_CMP:
            return p->oper2 != NULL && (p->oper2->mode == am_immed
                                        || fl_reg(p->oper2) >= 0);
        case K_TST:
            *pdreg = 1;
            return 1;
        default:
            return 0;
        }
    }
    if (kind == K_CMP && fl_isfield(p->oper2, b, d) && fl_reg(p->oper1) >= 0)
        return 2;
    return 0;
}

/* p changes the long d(Ab) by an operation a data register could do */
static int
fl_modifies(p, b, d)
    struct ocode   *p;
    int             b;
    long            d;
{
    int             kind;

    kind = fl_kind(p->opcode);
    return p->length == 4 && (kind == K_ARITH || kind == K_LOGIC)
        && p->opcode != op_asl && p->opcode != op_lsl
        && fl_isfield(p->oper2, b, d) && !(p->livef & FL_VC)
        && (fl_reg(p->oper1) >= 0 || p->oper1->mode == am_immed);
}

/* a new move.l from,to after at */
static struct ocode *
fl_insmove(at, from, to)
    struct ocode   *at;
    struct amode   *from, *to;
{
    struct ocode   *np;

    np = (struct ocode *) xalloc(sizeof(struct ocode));
    np->opcode = op_move;
    np->length = 4;
    np->oper1 = from;
    np->oper2 = to;
    np->live = at->live;
    np->livef = at->livef;
    np->back = at;
    np->fwd = at->fwd;
    if (at->fwd != NULL)
        at->fwd->back = np;
    else
        peep_tail = np;
    at->fwd = np;
    return np;
}

/*
 * The long at d(An) that p touches is read again at least min times before
 * anything can change it: keep it in a register nothing else uses there.
 */
static int
fl_keep(p, min, saved)
    struct ocode   *p;
    int             min;
    unsigned long   saved;
{
    struct ocode   *q, *last, *first;
    struct amode   *m, *t;
    unsigned long   bad, seen;
    long            d, d2;
    int             b, b2, how, n, uses, dreg, needd, r, k, all, which;

    if (p->length != 4 || p->oper1 == NULL)
        return 0;
    needd = 0;
    how = 0;
    m = NULL;
    if (p->opcode == op_move && fl_field(p->oper1, &b, &d)
        && fl_reg(p->oper2) >= 0 && fl_reg(p->oper2) != 8 + b) {
        m = p->oper1;
        how = 1;                /* load */
    }
    else if (p->opcode == op_move && fl_field(p->oper2, &b, &d)
             && fl_reg(p->oper1) >= 0) {
        m = p->oper2;
        how = 2;                /* store */
    }
    else if (fl_field(p->oper2, &b, &d) && fl_modifies(p, b, d)) {
        m = p->oper2;
        how = 3;                /* change */
        if (min < 2)
            return 0;
    }
    else if ((fl_field(p->oper1, &b, &d)
              || (fl_kind(p->opcode) == K_CMP
                  && fl_field(p->oper2, &b, &d)))
             && (k = fl_reads(p, b, d, &needd)) != 0
             && !(fl_writes(p) & R_A(b))) {
        m = k == 1 ? p->oper1 : p->oper2;
        how = 4;                /* another read */
        if (fl_memdst(p, &all) != NULL)
            return 0;
    }
    if (how == 0)
        return 0;
    bad = fl_names(p->oper1) | fl_names(p->oper2) | p->live;
    seen = 0UL;
    uses = 0;
    last = NULL;
    for (q = fl_next(p), n = 0; q != NULL && n < 100; q = fl_next(q), n++) {
        if (fl_is_bcc(q->opcode)) {
            seen |= q->live;
            continue;
        }
        if (fl_barrier(q) || is_fpu_op(q->opcode))
            break;
        dreg = 0;
        seen |= fl_names(q->oper1) | fl_names(q->oper2);
        if (fl_reads(q, b, d, &dreg)) {
            uses++;
            last = q;
            needd |= dreg;
            bad |= seen;
        }
        if (fl_writes(q) & R_A(b))
            break;
        if (fl_modifies(q, b, d)) {
            needd = 1;
            seen |= q->live;
            continue;
        }
        t = fl_memdst(q, &all);
        if (all)
            break;
        if (t != NULL) {
            if (fl_field(t, &b2, &d2) && b2 == b) {
                if (d2 < d + 4L && d < d2 + (long) q->length)
                    break;
            }
            else if (!fl_wordstore(q, t))
                break;
        }
        seen |= q->live;
    }
    if (last == NULL || uses < min)
        return 0;
    for (r = 0; r < 15; r++) {
        if (r > 1 && r != 8 && r != 9 && !(saved & fl_bits(r)))
            continue;
        if (r >= 8 && needd)
            break;
        if (bad & fl_bits(r))
            continue;
        if (r < 8) {
            /* the new move.l sets flags */
            if (how == 1 && fl_reg(p->oper2) >= 8 && (p->livef & FL_NZVC))
                continue;
            if (how == 4 && (p->livef & FL_NZVC
                             & ~fl_sets(p, fl_kind(p->opcode))))
                continue;
        }
        break;
    }
    if (r >= 15 || (r >= 8 && needd))
        return 0;
    first = p;
    switch (how) {
    case 1:
        (void) fl_insmove(p, p->oper2, fl_mkreg(r));
        break;
    case 2:
        (void) fl_insmove(p, p->oper1, fl_mkreg(r));
        break;
    case 3:
        p = fl_insmove(p, m, fl_mkreg(r));     /* not itself changed below */
        break;
    default:
        if (p->back == NULL)
            return 0;
        if (m == p->oper1)
            p->oper1 = fl_mkreg(r);
        else
            p->oper2 = fl_mkreg(r);
        first = fl_insmove(p->back, m, fl_mkreg(r));
        break;
    }
    for (q = p->fwd;; q = q->fwd) {
        if (is_comment(q->opcode) || fl_is_bcc(q->opcode))
            continue;           /* last is neither */
        which = fl_reads(q, b, d, &dreg);
        if (which == 1)
            q->oper1 = fl_mkreg(r);
        else if (which == 2)
            q->oper2 = fl_mkreg(r);
        if (q == last)
            break;
        if (which == 0 && fl_modifies(q, b, d)) {
            t = q->oper2;
            q->oper2 = fl_mkreg(r);
            q = fl_insmove(q, fl_mkreg(r), t);
        }
    }
    fl_refresh(first, last);
    return 1;
}

int
flow_keep()
{
    struct ocode   *p;
    unsigned long   saved;
    int             min, did;

    if (volatile_seen || !flow_live())
        return 0;
    saved = fl_saved();
    did = 0;
    for (min = 4; min > 0; min >>= 1)
        for (p = peep_head; p != NULL; p = p->fwd)
            if (!is_comment(p->opcode) && p->opcode != op_label
                && !fl_barrier(p) && !is_fpu_op(p->opcode))
                did |= fl_keep(p, min, saved);
    return did;
}

void
flow_opt(last)
    int             last;

/*
 * run the optimizations until they find no more; fl_sinkadd only in the
 * last call, because it hides the loops fl_preinc looks for.  Each keeps the live
 * fields right for the stretch it changes; what it frees elsewhere shows
 * in the next round.
 */
{
    struct ocode   *p, *nx;
    int             n, did;

    for (n = 0; n < 8; n++) {
        if (!flow_live())
            break;
        did = 0;
        if (n < 3)      /* the forms it looks for appear by the third */
            for (p = peep_head; p != NULL; p = p->fwd)
                if (p->opcode == op_label && fl_preinc(p)) {
                    did = 1;
                    if (!flow_live())
                        break;
                }
        if (fl_tab == NULL && did)
            break;
        for (p = peep_head; p != NULL; p = nx) {
            nx = p->fwd;
            if (is_comment(p->opcode) || p->opcode == op_label)
                continue;
            if (fl_useless(p)) {
                fl_delete(p);
                did = 1;
                continue;
            }
            switch (p->opcode) {
            case op_move:
                if (fl_zero_ext(p) || fl_commute(p) || fl_coalesce(p)
                    || fl_memtst(p) || fl_cmpm(p) || fl_revcmp(p)
                    || fl_lea(p) || fl_latecopy(p) || fl_copyprop(p))
                    did = 1;
                break;
            case op_tst:
                if (fl_memtst(p) || fl_regtst(p))
                    did = 1;
                break;
            case op_and: case op_andi:
                did |= fl_btst(p);
                break;
            case op_neg:
                did |= fl_neg(p);
                break;
            case op_asl: case op_lsl:
                did |= fl_bset(p);
                break;
            case op_addq: case op_add: case op_adda:
                if (fl_postinc(p) || fl_index(p) || fl_lea2(p)
                    || (last && fl_sinkadd(p)))
                    did = 1;
                break;
            case op_subq: case op_sub: case op_suba:
                if (fl_index(p) || (last && fl_sinkadd(p)))
                    did = 1;
                break;
            default:
                break;
            }
        }
        if (!did)
            break;
    }
    if (fl_tab != NULL) {
        free((char *) fl_tab);
        fl_tab = NULL;
    }
}
