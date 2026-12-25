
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
 * $Log:	Func.c,v $
 * Revision 3.33  90/04/05  22:29:34  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:23:49  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Func.c
 * 
 * function parsing routines
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

static int      defer_begin();
extern struct slit *pool_entry();
extern int      func_final_flush;
static void     defer_end();

extern char    *litlate();
extern SYM     *search();
extern SYM     *copysym();
extern          insert();

int             in_function = 0;

extern struct snode *compound();
extern struct snode *linestmt();
extern struct snode *joinsnode();
extern char    *xalloc();
extern char     __funcbuf[];
extern int      padstr();
extern int      fatal;
extern int      type_size();

/*
 * Lay out one parameter's frame offset and advance *poffsetp.
 *
 * Callers push char/short as 4-byte ints (parmlist).  Keep the declared
 * type on the SYM so &param / sizeof(param) are correct; place the object
 * in the low bytes of a big-endian 4-byte slot (char at +3, short at +2).
 */
static void
param_set_offset(sp1, poffsetp)
    SYM            *sp1;
    int            *poffsetp;
{
    int             size;
    int             base;
    SYM            *lsp;

    base = *poffsetp;
    if (sp1->tp != NULL && sp1->tp->type == bt_pointer
        && sp1->tp->val_flag == 0)
        size = 4;
    else if (sp1->tp != NULL) {
        size = type_size(sp1->tp);
        if (size <= 0)
            size = 4;
    }
    else
        size = 4;

    if (size == 1) {
        sp1->value.i = base + 3;
        *poffsetp = base + 4;
    }
    else if (size == 2) {
        sp1->value.i = base + 2;
        *poffsetp = base + 4;
    }
    else {
        /* Struct arguments take whole longs (push_struct, gen_parms). */
        sp1->value.i = base;
        *poffsetp = base + ((size + 3) & ~3);
    }

    if (sp1->name != NULL) {
        lsp = search(sp1->name, lsyms.head);
        if (lsp != NULL)
            lsp->value.i = sp1->value.i;
    }
}

/*
 * Spill a SAS/C register argument into a local-frame slot.  Caller
 * widened char/short to 4 bytes; keep the declared object in the low
 * bytes of that slot so &param / sizeof stay correct.
 */
static void
param_set_spill(sp1)
    SYM            *sp1;
{
    int             size;
    int             base;
    int             t;
    SYM            *lsp;

    size = 4;
    if (sp1->tp != NULL) {
        t = sp1->tp->type;
        if (t == bt_float || t == bt_double
            || t == bt_longlong || t == bt_ulonglong)
            size = 8;
    }
    if (lc_auto & 1)
        lc_auto++;
    lc_auto += size;
    base = -lc_auto;
    if (sp1->tp != NULL) {
        t = sp1->tp->type;
        if (t == bt_char || t == bt_uchar || t == bt_bool)
            sp1->value.i = base + 3;
        else if (t == bt_short || t == bt_ushort)
            sp1->value.i = base + 2;
        else
            sp1->value.i = base;
    }
    else
        sp1->value.i = base;

    if (sp1->name != NULL) {
        lsp = search(sp1->name, lsyms.head);
        if (lsp != NULL)
            lsp->value.i = sp1->value.i;
    }
}

static void
param_finish(sp1)
    SYM            *sp1;
{
    if (in_function == 1) {
        sp1->storage_class = sc_auto;
        sp1->storage_type = sc_parameter;
#ifdef  GENERATE_DBX
        dbx_ident(sp1);
#endif
    }
}

static void
param_layout(fn)
    SYM            *fn;
{
    SYM            *sp1;
    int             poffset;
    int             use_ra;

    poffset = 8;
    use_ra = fn_has_regparms(fn);
    if (use_ra)
        lc_auto = 0;
    if (fn == NULL || fn->tp == NULL)
        return;
    if (IS_SRET(fn->tp->btp))
        poffset = 12;   /* 8(A5): the caller's result pointer (SAS/C) */
    for (sp1 = fn->tp->lst.head; sp1 != NULL; sp1 = sp1->next) {
        if (use_ra && fn_param_reg(fn, sp1) >= 0)
            param_set_spill(sp1);
        else
            param_set_offset(sp1, &poffset);
        param_finish(sp1);
    }
}

extern int      castbegin();
extern int      declproto();

void    funcbottom(), block();

static struct enode *
inline_copy_expr(node)
    struct enode   *node;
{
    struct enode   *n;

    if (node == NULL)
        return NULL;
    n = (struct enode *) xalloc(SZ_ENODE);
    n->nodetype = node->nodetype;
    n->size = node->size;
    n->constflag = node->constflag;
    n->signedflag = node->signedflag;
    switch (node->nodetype) {
    case en_icon:
    case en_labcon:
    case en_autocon:
    case en_tempref:
        n->v.i = node->v.i;
        break;
    case en_nacon:
        n->v.sp = node->v.sp;
        break;
    case en_fcon:
        n->v.f = node->v.f;
        break;
    default:
        n->v.p[0] = inline_copy_expr(node->v.p[0]);
        n->v.p[1] = inline_copy_expr(node->v.p[1]);
        break;
    }
    return n;
}

static struct snode *
inline_copy_stmt(stmt)
    struct snode   *stmt;
{
    struct snode   *n;

    if (stmt == NULL)
        return NULL;
    n = (struct snode *) xalloc(sizeof(struct snode));
    n->stype = stmt->stype;
    n->line = stmt->line;
    n->value = stmt->value;
    n->exp = inline_copy_expr(stmt->exp);
    n->next = inline_copy_stmt(stmt->next);
    if (stmt->stype == st_for) {
        n->label = (long *) inline_copy_expr((struct enode *) stmt->label);
        n->s1 = inline_copy_stmt(stmt->s1);
        n->s2 = (struct snode *) inline_copy_expr((struct enode *) stmt->s2);
    }
    else if (stmt->stype == st_case) {
        n->label = stmt->label;
        n->s1 = inline_copy_stmt(stmt->s1);
        n->s2 = stmt->s2;
    }
    else {
        n->label = stmt->label;
        n->s1 = inline_copy_stmt(stmt->s1);
        n->s2 = inline_copy_stmt(stmt->s2);
    }
    return n;
}

static int
inline_addr_of_auto(node)
    struct enode   *node;
{
    if (node == NULL)
        return 0;
    if (node->nodetype == en_autocon)
        return 1;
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
        /* Address is consumed by the load; not &param. */
        if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_autocon)
            return 0;
        return inline_addr_of_auto(node->v.p[0]);
    case en_icon:
    case en_labcon:
    case en_nacon:
    case en_fcon:
    case en_tempref:
        return 0;
    default:
        if (inline_addr_of_auto(node->v.p[0]))
            return 1;
        return inline_addr_of_auto(node->v.p[1]);
    }
}

static int
inline_stmt_addr(stmt)
    struct snode   *stmt;
{
    while (stmt != NULL) {
        if (inline_addr_of_auto(stmt->exp))
            return 1;
        if (stmt->s1 != NULL && inline_stmt_addr(stmt->s1))
            return 1;
        if (stmt->s2 != NULL && stmt->stype != st_for
            && stmt->stype != st_case
            && inline_stmt_addr(stmt->s2))
            return 1;
        stmt = stmt->next;
    }
    return 0;
}

/*
 * Inlining of small static functions (the Mbed TLS constant-time
 * helpers: a few const locals and a return, called once per limb).
 *
 * inline_offer() records a function whose body is straight-line
 * expression statements ending in one return, with no calls, no
 * addresses of its autos and no floating point (labels - static data,
 * string literals - are file-wide: literals are dumped at the end), taking and
 * returning 4-byte integers or pointers on the stack.  inline_expand()
 * then rewrites each later call to it, before opt1()/allocation, into
 *
 *     (p1 = a1, p2 = a2, body..., return-value)
 *
 * with the parameters and locals in fresh slots of the caller's frame,
 * so the register allocator sees them like any other auto.  A slot
 * assigned once from a side-effect-free value and read once (or a
 * constant) is then forwarded into its use, when nothing between the
 * two stores anything but fresh slots the value does not read.
 */
#define INL_MAXCOST 200
#define INL_MAXITEMS 64

extern TYP     *deref();
extern char    *litlate();
extern int      natural_size();

static int
inl_leaf(nt)
    int             nt;
{
    /* en_asm/en_comment/en_stab*: v holds text or numbers, not nodes */
    return nt == en_icon || nt == en_fcon || nt == en_labcon
        || nt == en_nacon || nt == en_autocon || nt == en_tempref
        || nt == en_intrlab || nt == en_asm || nt == en_comment
        || nt == en_stabs || nt == en_stabn;
}

static int
inl_is_store(nt)
    int             nt;
{
    switch (nt) {
    case en_assign:
    case en_asadd: case en_asuadd: case en_assub: case en_asusub:
    case en_asmul: case en_asumul: case en_asdiv: case en_asudiv:
    case en_asmod: case en_asumod: case en_asrsh: case en_aslsh:
    case en_asand: case en_asor: case en_aseor:
    case en_ainc: case en_adec:
    case en_faincd: case en_fadecd: case en_faincs: case en_fadecs:
        return 1;
    }
    return 0;
}

static int
inl_is_ref4(node)
    struct enode   *node;
{
    return node != NULL
        && (node->nodetype == en_l_ref || node->nodetype == en_ul_ref)
        && node->size < 256 && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_autocon;
}

/* Body expression usable in an inline copy; adds its size to *cost. */
static int
inl_expr_ok(node, cost)
    struct enode   *node;
    int            *cost;
{
    int             nt;

    if (node == NULL)
        return 1;
    *cost += 1;
    nt = node->nodetype;
    switch (nt) {
    case en_fcall: case en_info: case en_asm: case en_stabs:
    case en_stabn: case en_comment: case en_intrlab:
    case en_fcon: case en_tempref:
    case en_clf: case en_cld: case en_cfd: case en_cdf: case en_cfl:
    case en_cdl: case en_f_ref: case en_d_ref:
    case en_fadecd: case en_faincd: case en_fnegd: case en_faddd:
    case en_fsubd: case en_fmuld: case en_fdivd: case en_fmodd:
    case en_fadecs: case en_faincs: case en_fnegs: case en_fadds:
    case en_fsubs: case en_fmuls: case en_fdivs: case en_fmods:
        return 0;
    case en_m_ref:
        return 0;       /* v.p[1] is a size, not a tree */
    case en_labcon:
        /* a literal is dumped after its own function: keep it there */
        return pool_entry((long) node->v.i) == NULL;
    }
    if (inl_leaf(nt))
        return 1;
    return inl_expr_ok(node->v.p[0], cost)
        && inl_expr_ok(node->v.p[1], cost);
}

/* a 4-byte value (a small constant has a smaller natural size) */
static int
inl_size4(node)
    struct enode   *node;
{
    if (node->nodetype == en_icon)
        return node->size != 8;
    return natural_size(node) == 4;
}

static int
inl_type4(tp)
    TYP            *tp;
{
    if (tp == NULL || tp->size != 4)
        return 0;
    switch (tp->type) {
    case bt_long: case bt_ulong: case bt_unsigned: case bt_enum:
        return 1;
    case bt_pointer:
        return tp->val_flag == 0;
    }
    return 0;
}

/* a char or short parameter type (passed widened in its stack long) */
static int
inl_type_narrow(tp)
    TYP            *tp;
{
    if (tp == NULL)
        return 0;
    switch (tp->type) {
    case bt_char: case bt_uchar: case bt_short: case bt_ushort:
        return tp->size == 1 || tp->size == 2;
    }
    return 0;
}

#define INL_MAXCONT 8
#define INL_EXTERN_MAXCOST 24   /* extern bodies stay: inline only tiny ones */

static struct enode *
inl_zero()
{
    struct enode   *z;

    z = makenode(en_icon, 0L, NULL);
    z->size = 4;
    return z;
}

static struct enode *
inl_seq(a, b)
    struct enode   *a, *b;
{
    struct enode   *e;

    e = makenode(en_void, a, b);
    e->size = b->size;
    e->signedflag = b->signedflag;
    return e;
}

/*
 * A function body of expression statements, returns and if/else as one
 * expression: "if (c) return a; s; return b;" is c ? a : (s, b).  The
 * statements after an if are copied into both arms (conts[] holds the
 * lists still to run when a list ends).  NULL when the body has any
 * other statement, or a value function can end without a return.
 */
/*
 * Copying the statements after an if into both arms doubles the work per
 * if: a body with a run of ifs (any large function) took gigabytes before
 * the cost check could refuse it.  Only small bodies are inlined, so give
 * up after this many steps.
 */
#define INL_SEXPR_BUDGET 400
static int      inl_budget;

static struct enode *
inl_sexpr(st, conts, ncont, isvoid)
    struct snode   *st;
    struct snode  **conts;
    int             ncont, isvoid;
{
    struct snode   *c2[INL_MAXCONT];
    struct enode   *a, *b, *e;
    int             i;

    if (--inl_budget < 0)
        return NULL;

    while (st != NULL && st->stype == st_expr && st->exp == NULL)
        st = st->next;
    if (st == NULL) {
        if (ncont > 0)
            return inl_sexpr(conts[ncont - 1], conts, ncont - 1, isvoid);
        return isvoid ? inl_zero() : NULL;
    }
    switch (st->stype) {
    case st_expr:
        b = inl_sexpr(st->next, conts, ncont, isvoid);
        if (b == NULL)
            return NULL;
        return inl_seq(inline_copy_expr(st->exp), b);
    case st_return:
        if (isvoid)
            return st->exp == NULL ? inl_zero() : NULL;
        if (st->exp == NULL)
            return NULL;
        if (!inl_size4(st->exp)) {
            /* a char or short value: widened as its own type says */
            switch (st->exp->nodetype) {
            case en_b_ref: case en_ub_ref:
                e = makenode(en_cbl, inline_copy_expr(st->exp), NULL);
                break;
            case en_w_ref: case en_uw_ref:
                e = makenode(en_cwl, inline_copy_expr(st->exp), NULL);
                break;
            default:
                return NULL;
            }
            e->size = 4;
            e->signedflag = st->exp->nodetype == en_b_ref
                || st->exp->nodetype == en_w_ref;
            return e;
        }
        return inline_copy_expr(st->exp);
    case st_if:
        if (st->exp == NULL || ncont >= INL_MAXCONT - 1)
            return NULL;
        for (i = 0; i < ncont; i++)
            c2[i] = conts[i];
        i = ncont;
        if (st->next != NULL)
            c2[i++] = st->next;
        a = inl_sexpr(st->s1, c2, i, isvoid);
        b = inl_sexpr(st->s2, c2, i, isvoid);
        if (a == NULL || b == NULL)
            return NULL;
        e = makenode(en_cond, inline_copy_expr(st->exp), inl_seq(a, b));
        e->size = 4;
        e->signedflag = a->signedflag;
        return e;
    }
    return NULL;
}

/* a return with a value anywhere in an if/expression body */
static int
inl_has_value_return(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (st->stype == st_return && st->exp != NULL)
            return 1;
        if (st->stype == st_if && (inl_has_value_return(st->s1)
                                   || inl_has_value_return(st->s2)))
            return 1;
    }
    return 0;
}

/* only expression, return and if statements (debug lines hold no trees) */
static int
inl_stmts_ok(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (st->stype == st_if) {
            if (!inl_stmts_ok(st->s1) || !inl_stmts_ok(st->s2))
                return 0;
        }
        else if (st->stype != st_expr && st->stype != st_return)
            return 0;
    }
    return 1;
}

void
inline_offer(sp, stmt)
    SYM            *sp;
    struct snode   *stmt;
{
    struct ac_inline *rec;
    struct snode   *st;
    struct enode   *ref;
    SYM            *p;
    int             n, cost, i, saveg, isvoid, straight, maxcost;

    if (sp == NULL || sp->tp == NULL || ac_ninline >= AC_MAX_INLINE
        || (sp->storage_class != sc_static
            && sp->storage_class != sc_global
            && sp->storage_class != sc_external)   /* defined after a prototype */
        || (sp->tp->qualifiers & QUAL_VARIADIC)
        || sp->tp->btp == NULL)
        return;
    isvoid = sp->tp->btp->type == bt_void;
    if (!isvoid && !inl_type4(sp->tp->btp))
        return;
    /*
     * Stack parameters in order (a char or short one sits in the low
     * bytes of its long); register arguments anywhere, 4 bytes.
     */
    n = 0;
    i = 0;
    for (p = sp->tp->lst.head; p != NULL; p = p->next) {
        if (n >= AC_INLINE_MAXPARM)
            return;
        if (!fn_uses_regargs(sp) || fn_param_reg(sp, p) < 0) {
            if (inl_type4(p->tp)) {
                if (p->value.i != 8 + 4 * i)
                    return;
            }
            else if (!inl_type_narrow(p->tp)
                     || p->value.i != 8 + 4 * i + 4 - p->tp->size)
                return;
            i++;
        }
        else if (!inl_type4(p->tp) && !inl_type_narrow(p->tp))
            return;
        n++;
    }
    maxcost = sp->storage_class == sc_static ? INL_MAXCOST
        : INL_EXTERN_MAXCOST;
    straight = !isvoid;
    cost = 0;
    for (st = stmt; st != NULL && straight; st = st->next) {
        if (st->s1 != NULL || st->s2 != NULL || st->exp == NULL)
            straight = 0;
        else if (st->stype == st_return) {
            if (st->next != NULL || !inl_size4(st->exp))
                straight = 0;
        }
        else if (st->stype != st_expr)
            straight = 0;
        else if (st->next == NULL)
            straight = 0;
        if (straight
            && (!inl_expr_ok(st->exp, &cost) || cost > maxcost))
            return;
    }
    if (stmt == NULL || !inl_stmts_ok(stmt) || inline_stmt_addr(stmt))
        return;
    if (!straight) {
        /* if/else and void bodies: the whole body as one expression */
        struct enode   *be;

        inl_budget = INL_SEXPR_BUDGET;
        be = inl_sexpr(stmt, (struct snode **) NULL, 0, isvoid);
        /*
         * AC types void as long: a "value" function with no return is a
         * void one (using the value of one that falls off its end is
         * undefined anyway).
         */
        if (be == NULL && !isvoid && !inl_has_value_return(stmt)) {
            isvoid = 1;
            inl_budget = INL_SEXPR_BUDGET;
            be = inl_sexpr(stmt, (struct snode **) NULL, 0, 1);
        }
        cost = 0;
        if (be == NULL || !inl_expr_ok(be, &cost)
            || cost > (maxcost < INL_EXTERN_MAXCOST ? maxcost
                       : INL_EXTERN_MAXCOST))
            return;
        st = (struct snode *) xalloc(sizeof(struct snode));
        st->stype = isvoid ? st_expr : st_return;
        st->exp = be;
        st->next = NULL;
        st->s1 = st->s2 = NULL;
        st->label = NULL;
        st->value = 0;
        st->line = stmt->line;
        st->file = stmt->file;
        stmt = st;
    }
    rec = &ac_inlines[ac_ninline];
    saveg = global_flag;
    global_flag = 1;
    rec->name = litlate(sp->name);
    global_flag = saveg;
    rec->sym = sp;
    rec->nparms = n;
    rec->locbytes = (int) lc_auto;
    /* parameter types live on the local heap: keep the reference node */
    saveg = global_flag;
    global_flag = 1;
    i = 0;
    for (p = sp->tp->lst.head; p != NULL; p = p->next) {
        rec->parm_off[i] = p->value.i;
        ref = makenode(en_autocon, 0L, NULL);
        (void) deref(&ref, p->tp);
        rec->parm_ref[i] = ref;
        i++;
    }
    global_flag = saveg;
    rec->body = inline_copy_for_call(stmt);
    ac_ninline++;
}

static void
inl_remap(node, rec, new_parm, loc_base)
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
        if (node->v.i < 0)
            node->v.i = loc_base + rec->locbytes + node->v.i;
        return;
    }
    if (inl_leaf(node->nodetype))
        return;
    inl_remap(node->v.p[0], rec, new_parm, loc_base);
    inl_remap(node->v.p[1], rec, new_parm, loc_base);
}

/* occurrences of slot off; *stores gets those that are store targets */
static int
inl_count(node, off, stores)
    struct enode   *node;
    long            off;
    int            *stores;
{
    int             n;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_autocon)
        return node->v.i == off;
    if (inl_leaf(node->nodetype))
        return 0;
    if (inl_is_store(node->nodetype) && node->v.p[0] != NULL
        && node->v.p[0]->v.p[0] != NULL
        && node->v.p[0]->v.p[0]->nodetype == en_autocon
        && node->v.p[0]->v.p[0]->v.i == off)
        *stores += 1;
    n = inl_count(node->v.p[0], off, stores);
    return n + inl_count(node->v.p[1], off, stores);
}

/* no stores, no calls */
static int
inl_pure(node)
    struct enode   *node;
{
    if (node == NULL)
        return 1;
    if (node->nodetype == en_fcall || node->nodetype == en_asm
        || inl_is_store(node->nodetype))
        return 0;
    if (inl_leaf(node->nodetype))
        return 1;
    return inl_pure(node->v.p[0]) && inl_pure(node->v.p[1]);
}

/*
 * Every store in node is to a fresh slot (lo <= off < hi) other than
 * the slots in avoid[]; no calls.
 */
static int
inl_stores_fresh(node, lo, hi, avoid, navoid)
    struct enode   *node;
    long            lo, hi;
    long           *avoid;
    int             navoid;
{
    struct enode   *t;
    int             i;

    if (node == NULL)
        return 1;
    if (node->nodetype == en_fcall || node->nodetype == en_asm)
        return 0;
    if (inl_leaf(node->nodetype))
        return 1;
    if (inl_is_store(node->nodetype)) {
        t = node->v.p[0];
        if (t == NULL || t->nodetype == en_autocon || inl_leaf(t->nodetype)
            || t->v.p[0] == NULL || t->v.p[0]->nodetype != en_autocon
            || t->v.p[0]->v.i < lo || t->v.p[0]->v.i >= hi)
            return 0;
        for (i = 0; i < navoid; i++)
            if (t->v.p[0]->v.i == avoid[i])
                return 0;
    }
    return inl_stores_fresh(node->v.p[0], lo, hi, avoid, navoid)
        && inl_stores_fresh(node->v.p[1], lo, hi, avoid, navoid);
}

/* the autos node reads, into set[] (at most 16; returns -1 if more) */
static int
inl_autos(node, set, n)
    struct enode   *node;
    long           *set;
    int             n;
{
    int             i;

    if (node == NULL || n < 0)
        return n;
    if (node->nodetype == en_autocon) {
        for (i = 0; i < n; i++)
            if (set[i] == node->v.i)
                return n;
        if (n >= 16)
            return -1;
        set[n] = node->v.i;
        return n + 1;
    }
    if (inl_leaf(node->nodetype))
        return n;
    n = inl_autos(node->v.p[0], set, n);
    return inl_autos(node->v.p[1], set, n);
}

/* replace the 4-byte reads of slot off in node by copies of val */
static int
inl_subst(node, off, val)
    struct enode   *node;
    long            off;
    struct enode   *val;
{
    int             n;

    if (node == NULL || inl_leaf(node->nodetype))
        return 0;
    if (node->nodetype == en_l_ref || node->nodetype == en_ul_ref) {
        if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_autocon
            && node->v.p[0]->v.i == off) {
            *node = *inline_copy_expr(val);
            return 1;
        }
    }
    n = inl_subst(node->v.p[0], off, val);
    return n + inl_subst(node->v.p[1], off, val);
}

/* all reads of slot off in node are 4-byte (not bitfield) references */
static int
inl_reads_ref4(node, off)
    struct enode   *node;
    long            off;
{
    if (node == NULL)
        return 1;
    if (node->nodetype == en_autocon)
        return node->v.i != off;
    if (inl_leaf(node->nodetype))
        return 1;
    if (node->v.p[0] != NULL && node->v.p[0]->nodetype == en_autocon
        && node->v.p[0]->v.i == off)
        return inl_is_ref4(node);
    return inl_reads_ref4(node->v.p[0], off)
        && inl_reads_ref4(node->v.p[1], off);
}

/*
 * items[i] is t = E and t is stored again: when the next item that
 * mentions t is t = F(t) reading t once, make it t = F(E) and drop
 * items[i].  The usual single-definition forwarding then finishes the
 * chain of y = ...; y = y >> 31; return -y; from the inlined helpers.
 */
static int
inl_chain(items, n, i, off, lo, hi)
    struct enode  **items;
    int             n, i;
    long            off, lo, hi;
{
    struct enode   *init, *use;
    long            rd[16];
    int             j, k, st, nrd;

    init = items[i]->v.p[1];
    for (j = i + 1; j < n; j++) {
        st = 0;
        if (items[j] != NULL && inl_count(items[j], off, &st) != 0)
            break;
    }
    if (j >= n)
        return 0;
    use = items[j];
    if (use->nodetype != en_assign || !inl_is_ref4(use->v.p[0])
        || use->v.p[0]->v.p[0]->v.i != off || !inl_pure(use->v.p[1])
        || !inl_size4(use->v.p[1]) || !inl_reads_ref4(use->v.p[1], off))
        return 0;
    st = 0;
    if (inl_count(use->v.p[1], off, &st) != 1 || st != 0)
        return 0;
    nrd = inl_autos(init, rd, 0);
    if (nrd < 0)
        return 0;
    for (k = i + 1; k < j; k++)
        if (items[k] != NULL
            && !inl_stores_fresh(items[k], lo, hi, rd, nrd))
            return 0;
    (void) inl_subst(use->v.p[1], off, init);
    items[i] = NULL;
    return 1;
}

static int
inl_forward(items, n, lo, hi)
    struct enode  **items;
    int             n;
    long            lo, hi;
{
    struct enode   *def, *init;
    long            off, rd[16];
    int             i, j, k, cnt, st, total, nrd, changed;

    changed = 0;
    for (i = 0; i < n - 1; i++) {
        def = items[i];
        if (def == NULL || def->nodetype != en_assign
            || !inl_is_ref4(def->v.p[0]))
            continue;
        off = def->v.p[0]->v.p[0]->v.i;
        if (off < lo || off >= hi)
            continue;
        init = def->v.p[1];
        st = 0;
        if (!inl_pure(init) || !inl_size4(init)
            || inl_count(init, off, &st) != 0)
            continue;
        total = 0;
        st = 0;
        for (k = 0; k < n; k++) {
            if (items[k] == NULL)
                continue;
            cnt = inl_count(items[k], off, &st);
            if (k < i && cnt != 0)
                break;
            if (!inl_reads_ref4(k == i ? init : items[k], off))
                break;
            total += cnt;
        }
        if (k == n && st > 1 && inl_chain(items, n, i, off, lo, hi)) {
            changed = 1;
            continue;
        }
        if (k < n || st != 1)
            continue;
        total -= 1;     /* the definition */
        if (total == 0) {
            items[i] = NULL;
            changed = 1;
            continue;
        }
        if (total != 1 && init->nodetype != en_icon)
            continue;
        nrd = inl_autos(init, rd, 0);
        if (nrd < 0)
            continue;
        for (j = i + 1; j < n; j++) {
            if (items[j] == NULL)
                continue;
            st = 0;
            if (!inl_stores_fresh(items[j], lo, hi, rd, nrd))
                break;
            if (inl_count(items[j], off, &st) != 0)
                break;
        }
        if (j >= n)
            continue;
        if (!inl_stores_fresh(items[j], lo, hi, rd, nrd))
            continue;
        /* a constant may also be read by later items: check them all */
        if (total > 1) {
            for (k = j + 1; k < n; k++)
                if (items[k] != NULL
                    && !inl_stores_fresh(items[k], lo, hi, rd, nrd))
                    break;
            if (k < n)
                continue;
        }
        for (k = j; k < n; k++)
            if (items[k] != NULL)
                (void) inl_subst(items[k], off, init);
        items[i] = NULL;
        changed = 1;
    }
    return changed;
}

static struct ac_inline *
inl_find(name)
    char           *name;
{
    int             i;

    if (name == NULL)
        return NULL;
    for (i = 0; i < ac_ninline; i++)
        if (strcmp(name, ac_inlines[i].name) == 0)
            return &ac_inlines[i];
    return NULL;
}

static void inl_expand_expr();

static void     inl_note_range();

static void
inl_call(node)
    struct enode   *node;
{
    struct ac_inline *rec;
    struct enode   *info, *chain, *args[AC_INLINE_MAXPARM];
    struct enode   *items[INL_MAXITEMS], *e, *ref;
    struct snode   *body, *st;
    long            new_parm[AC_INLINE_MAXPARM];
    long            base0, loc_base;
    int             n, i;

    if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon)
        return;
    rec = inl_find(node->v.p[0]->v.sp);
    if (rec == NULL)
        return;
    info = node->v.p[1];
    if (info != NULL && info->nodetype != en_info)
        return;
    if (info != NULL && info->constflag == 2)
        return;     /* local pragma base: a library call */
    n = 0;
    chain = info != NULL ? info->v.p[0] : NULL;
    for (; chain != NULL; chain = chain->v.p[1]) {
        if (n >= rec->nparms || chain->v.p[0] == NULL
            || !inl_size4(chain->v.p[0]))
            return;
        n++;
    }
    if (n != rec->nparms)
        return;
    i = n;
    for (chain = info != NULL ? info->v.p[0] : NULL; chain != NULL;
         chain = chain->v.p[1])
        args[--i] = chain->v.p[0];  /* the list is last argument first */

    if (lc_auto & 1)
        ++lc_auto;
    base0 = -(long) lc_auto;
    lc_auto += rec->locbytes;
    if (lc_auto & 1)
        ++lc_auto;
    loc_base = -(long) lc_auto;
    for (i = 0; i < n; i++) {
        lc_auto += 4;
        new_parm[i] = -(long) lc_auto;
    }

    body = inline_copy_stmt(rec->body);
    n = 0;
    for (i = 0; i < rec->nparms; i++) {
        ref = inline_copy_expr(rec->parm_ref[i]);
        ref->v.p[0]->v.i = new_parm[i];
        /* a char / short parameter: store the value before its widening */
        if (((ref->nodetype == en_b_ref || ref->nodetype == en_ub_ref)
             && args[i]->nodetype == en_cbl)
            || ((ref->nodetype == en_w_ref || ref->nodetype == en_uw_ref)
                && args[i]->nodetype == en_cwl))
            args[i] = args[i]->v.p[0];
        items[n++] = makenode(en_assign, ref, args[i]);
    }
    for (st = body; st != NULL; st = st->next) {
        inl_remap(st->exp, rec, new_parm, loc_base);
        /* a, b, c: separate items, so the forwarding below sees each */
        for (e = st->exp; e != NULL && e->nodetype == en_void
             && e->v.p[0] != NULL && e->v.p[1] != NULL; e = e->v.p[1]) {
            if (n >= INL_MAXITEMS)
                return;     /* nothing changed yet (slots stay unused) */
            items[n++] = e->v.p[0];
        }
        if (n >= INL_MAXITEMS)
            return;
        items[n++] = e;
    }
    while (inl_forward(items, n, -(long) lc_auto, base0))
        ;
    inl_note_range(-(long) lc_auto, base0);
    e = items[n - 1];
    for (i = n - 2; i >= 0; i--)
        if (items[i] != NULL)
            e = makenode(en_void, items[i], e);
    *node = *e;
}

/*
 * Frame slots inl_call() takes for one expansion are read and written only
 * inside the top-level expression being expanded: the call becomes a comma
 * expression over them.  Record each range with an id for that expression;
 * Analyze allocate() lets temporaries of different expressions share a
 * register (they are never live at the same time), which whole-function
 * allocation could not do once inlining made dozens of them.
 */
#define INL_MAXRANGES 1024
static long     inl_range_lo[INL_MAXRANGES];
static long     inl_range_hi[INL_MAXRANGES];
static int      inl_range_expr[INL_MAXRANGES];
static int      inl_nranges = 0;
static int      inl_expr_id = 0;

static void
inl_note_range(lo, hi)
    long            lo, hi;
{
    if (inl_nranges < INL_MAXRANGES && inl_expr_id != 0) {
        inl_range_lo[inl_nranges] = lo;
        inl_range_hi[inl_nranges] = hi;
        inl_range_expr[inl_nranges] = inl_expr_id;
        inl_nranges++;
    }
}

/* the expression id of an inliner temporary at frame offset off, else 0 */
int
inl_slot_expr(off)
    long            off;
{
    int             i;

    for (i = 0; i < inl_nranges; i++)
        if (off >= inl_range_lo[i] && off < inl_range_hi[i])
            return inl_range_expr[i];
    return 0;
}

static void
inl_expand_expr(node)
    struct enode   *node;
{
    struct enode   *chain;

    if (node == NULL || inl_leaf(node->nodetype))
        return;
    if (node->nodetype == en_info) {
        for (chain = node->v.p[0]; chain != NULL; chain = chain->v.p[1])
            inl_expand_expr(chain->v.p[0]);
        return;
    }
    if (node->nodetype == en_m_ref) {
        inl_expand_expr(node->v.p[0]);
        return;
    }
    inl_expand_expr(node->v.p[0]);
    inl_expand_expr(node->v.p[1]);
    if (node->nodetype == en_fcall)
        inl_call(node);
}

/* expand calls in one top-level expression, its temporaries tagged */
static void
inl_expand_top(node)
    struct enode   *node;
{
    if (node == NULL)
        return;
    ++inl_expr_id;
    inl_expand_expr(node);
}

static void
inline_expand_stmts(stmt)
    struct snode   *stmt;
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (stmt->stype == st_goto || stmt->stype == st_label
            || stmt->stype == st_asm || stmt->stype == st_comment
            || stmt->stype == st_stabn || stmt->stype == st_stabs)
            continue;
        inl_expand_top(stmt->exp);
        if (stmt->stype == st_for) {
            inl_expand_top((struct enode *) stmt->label);
            inl_expand_top((struct enode *) stmt->s2);
            inline_expand_stmts(stmt->s1);
        }
        else if (stmt->stype == st_case) {
            inline_expand_stmts(stmt->s1);
        }
        else {
            inline_expand_stmts(stmt->s1);
            if (stmt->s2 != NULL && stmt->stype != st_switch)
                inline_expand_stmts(stmt->s2);
        }
    }
}

void
inline_expand(stmt)
    struct snode   *stmt;
{
    inl_nranges = 0;
    inl_expr_id = 0;
    if (ac_ninline == 0)
        return;
    inline_expand_stmts(stmt);
}

/* a deferred function, at last generated: calls defined since then */
static void
inline_expand_more(stmt)
    struct snode   *stmt;
{
    if (ac_ninline != 0)
        inline_expand_stmts(stmt);
}

/*
 * Loop-invariant code motion.  In each while, do and for loop, a pure
 * integer expression that multiplies, divides or takes a remainder and
 * reads only constants and autos the loop never stores is computed once
 * in a fresh slot before the loop (before a for's initialiser):
 *
 *     for (x = 0; x < w; x++) ... y * 255 / 150 ...
 *  -> t = y * 255 / 150; for (x = 0; x < w; x++) ... t ...
 *
 * Only autos whose address is never taken (each use is a scalar load or
 * store of the slot itself) count as invariant, so a store through a
 * pointer or a call cannot change them.  Division and remainder move
 * only by a nonzero constant: moved code runs even where the loop
 * would not have reached it, and must not trap.  Loops holding a label
 * (a goto could enter past the new code) or inline assembler are left
 * alone.  Inner loops go first, so what is invariant in an outer loop
 * too moves out again.
 */
static int      const_known();
static int      licm_p1();
#define LICM_MAXSLOTS 256
#define LICM_MAXTEMPS 24

static long     licm_addr[LICM_MAXSLOTS];   /* autos whose address is taken */
static int      licm_naddr;
static int      licm_overflow;
static long     licm_wr[LICM_MAXSLOTS];     /* autos the loop stores */
static int      licm_wrsz[LICM_MAXSLOTS];   /* and the store's width */
static int      licm_nwr;
static struct enode *licm_exp[LICM_MAXTEMPS];
static struct enode *licm_tmp[LICM_MAXTEMPS];
static int      licm_ntemp;
static struct snode *licm_root;             /* the function's statements */
static struct snode *licm_vst[LICM_MAXTEMPS];   /* invariant variable stores */
static int      licm_nvar;

/* v.p[1] is a tree (en_m_ref's is a size, en_info's a hint chain) */
static int
licm_p1(nt)
    int             nt;
{
    return nt != en_m_ref && nt != en_info;
}

static int
licm_scalar_ref(nt)
    int             nt;
{
    return nt == en_b_ref || nt == en_ub_ref || nt == en_w_ref
        || nt == en_uw_ref || nt == en_l_ref || nt == en_ul_ref;
}

/* the slot of a scalar load or store of an auto, else 0 */
static int
licm_auto_ref(node, off)
    struct enode   *node;
    long           *off;
{
    if (node == NULL || !licm_scalar_ref(node->nodetype)
        || node->v.p[0] == NULL || node->v.p[0]->nodetype != en_autocon)
        return 0;
    *off = node->v.p[0]->v.i;
    return 1;
}

/* the width in bytes of a scalar load or store */
static int
licm_rsz(node)
    struct enode   *node;
{
    switch (node->nodetype) {
    case en_b_ref: case en_ub_ref:
        return 1;
    case en_w_ref: case en_uw_ref:
        return 2;
    }
    return 4;
}

/* 1 if the loop stores any byte of [off, off + sz) */
static int
licm_wr_hit(off, sz)
    long            off;
    int             sz;
{
    int             i;

    for (i = 0; i < licm_nwr; i++)
        if (licm_wr[i] < off + sz && off < licm_wr[i] + licm_wrsz[i])
            return 1;
    return 0;
}

static int
licm_near(list, n, off)
    long           *list;
    int             n;
    long            off;
{
    int             i;

    for (i = 0; i < n; i++)
        if (off > list[i] - 4 && off < list[i] + 4)
            return 1;
    return 0;
}

/* autos used other than through a scalar load or store of the slot */
static void
licm_addr_expr(node)
    struct enode   *node;
{
    if (node == NULL)
        return;
    if (node->nodetype == en_autocon) {
        if (licm_naddr < LICM_MAXSLOTS)
            licm_addr[licm_naddr++] = node->v.i;
        else
            licm_overflow = 1;
        return;
    }
    if (licm_scalar_ref(node->nodetype) && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_autocon)
        return;
    if (inl_leaf(node->nodetype))
        return;
    licm_addr_expr(node->v.p[0]);
    if (licm_p1(node->nodetype))
        licm_addr_expr(node->v.p[1]);
}

static void
licm_addr_stmt(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        licm_addr_expr(st->exp);
        if (st->stype == st_for) {
            licm_addr_expr((struct enode *) st->label);
            licm_addr_expr((struct enode *) st->s2);
            licm_addr_stmt(st->s1);
        }
        else if (st->stype == st_case)
            licm_addr_stmt(st->s1);
        else {
            licm_addr_stmt(st->s1);
            licm_addr_stmt(st->s2);
        }
    }
}

/* autos the loop stores; returns 0 for code LICM must leave alone */
static int
licm_wr_expr(node)
    struct enode   *node;
{
    long            off;

    if (node == NULL)
        return 1;
    if (node->nodetype == en_asm)
        return 0;
    if (inl_leaf(node->nodetype))
        return 1;
    if (inl_is_store(node->nodetype)
        && licm_auto_ref(node->v.p[0], &off)) {
        if (licm_nwr >= LICM_MAXSLOTS)
            return 0;
        licm_wrsz[licm_nwr] = licm_rsz(node->v.p[0]);
        licm_wr[licm_nwr++] = off;
    }
    if (!licm_wr_expr(node->v.p[0]))
        return 0;
    return !licm_p1(node->nodetype) || licm_wr_expr(node->v.p[1]);
}

static int
licm_wr_stmt(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (st->stype == st_label || st->stype == st_asm)
            return 0;
        if (!licm_wr_expr(st->exp))
            return 0;
        if (st->stype == st_for) {
            if (!licm_wr_expr((struct enode *) st->label)
                || !licm_wr_expr((struct enode *) st->s2)
                || !licm_wr_stmt(st->s1))
                return 0;
        }
        else if (st->stype == st_case) {
            if (!licm_wr_stmt(st->s1))
                return 0;
        }
        else if (!licm_wr_stmt(st->s1) || !licm_wr_stmt(st->s2))
            return 0;
    }
    return 1;
}

/*
 * 1 for a pure 32-bit integer expression of constants and invariant
 * autos; *cost counts its multiplies, divides and remainders.
 */
static int
licm_inv(node, cost)
    struct enode   *node;
    int            *cost;
{
    long            off;
    struct enode   *d;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        return node->size != 8;
    case en_autocon: case en_nacon: case en_labcon:
        return 1;   /* an address: the same everywhere in the function */
    case en_b_ref: case en_ub_ref: case en_w_ref:
    case en_uw_ref: case en_l_ref: case en_ul_ref:
        return licm_auto_ref(node, &off)
            && !licm_near(licm_addr, licm_naddr, off)
            && !licm_wr_hit(off, licm_rsz(node));
    case en_cbl: case en_cwl: case en_cbw: case en_uminus: case en_compl:
        return node->size != 8 && licm_inv(node->v.p[0], cost);
    case en_mul: case en_umul:
        *cost += 1;
        /* fall through */
    case en_add: case en_uadd: case en_sub: case en_usub:
    case en_lsh: case en_rsh: case en_and: case en_or: case en_xor:
        return node->size != 8 && licm_inv(node->v.p[0], cost)
            && licm_inv(node->v.p[1], cost);
    case en_div: case en_udiv: case en_mod: case en_umod:
        d = node->v.p[1];
        if (node->size == 8 || d == NULL)
            return 0;
        if (d->nodetype == en_icon) {
            if (d->v.i == 0 || d->v.i == -1L)
                return 0;
        }
        else if (!licm_inv(d, cost))
            return 0;   /* an invariant divisor: moved under a guard */
        *cost += 1;
        return licm_inv(node->v.p[0], cost);
    case en_fcall:
        /* a const function (Func.c const_known) of invariant arguments */
        if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon
            || !const_known(node->v.p[0]->v.sp) || node->size == 8)
            return 0;
        if (node->v.p[1] != NULL) {
            if (node->v.p[1]->nodetype != en_info)
                return 0;
            for (d = node->v.p[1]->v.p[0]; d != NULL; d = d->v.p[1])
                if (d->nodetype != en_void || !licm_inv(d->v.p[0], cost))
                    return 0;
        }
        *cost += 2;
        return 1;
    }
    return 0;
}

/*
 * e with every division by a variable guarded: (d != 0 ? e : 0).  Code
 * moved ahead runs where the source might not have divided at all.
 */
static void
licm_divisors(node, list, n)
    struct enode   *node, **list;
    int            *n;
{
    if (node == NULL || inl_leaf(node->nodetype))
        return;
    switch (node->nodetype) {
    case en_div: case en_udiv: case en_mod: case en_umod:
        if (node->v.p[1] != NULL && node->v.p[1]->nodetype != en_icon
            && *n < 8)
            list[(*n)++] = node->v.p[1];
        break;
    }
    licm_divisors(node->v.p[0], list, n);
    if (licm_p1(node->nodetype))
        licm_divisors(node->v.p[1], list, n);
}

static struct enode *
licm_guard(e)
    struct enode   *e;
{
    struct enode   *list[8], *c, *t, *z;
    int             n, i;

    n = 0;
    licm_divisors(e, list, &n);
    if (n == 0)
        return e;
    c = NULL;
    for (i = 0; i < n; i++) {
        z = makenode(en_icon, 0L, NULL);
        t = makenode(en_ne, inline_copy_expr(list[i]), z);
        c = c == NULL ? t : makenode(en_land, c, t);
    }
    z = makenode(en_icon, 0L, NULL);
    t = makenode(en_cond, c, makenode(en_void, e, z));
    t->size = e->size;
    t->signedflag = e->signedflag;
    return t;
}

static int
licm_same(a, b)
    struct enode   *a, *b;
{
    if (a == NULL || b == NULL)
        return a == b;
    if (a->nodetype != b->nodetype || a->size != b->size
        || a->signedflag != b->signedflag)
        return 0;
    if (a->nodetype == en_icon || a->nodetype == en_autocon)
        return a->v.i == b->v.i;
    if (a->nodetype == en_nacon)
        return a->v.sp != NULL && b->v.sp != NULL
            && strcmp(a->v.sp, b->v.sp) == 0;
    if (inl_leaf(a->nodetype))
        return 0;
    return licm_same(a->v.p[0], b->v.p[0])
        && licm_same(a->v.p[1], b->v.p[1]);
}

/* the load of a fresh slot holding the value of node */
static struct enode *
licm_temp(node)
    struct enode   *node;
{
    struct enode   *ref;
    int             i;

    for (i = 0; i < licm_ntemp; i++)
        if (licm_same(licm_exp[i], node))
            return inline_copy_expr(licm_tmp[i]);
    if (licm_ntemp >= LICM_MAXTEMPS)
        return NULL;
    if (lc_auto & 1)
        ++lc_auto;
    lc_auto += 4;
    ref = makenode(node->signedflag ? en_l_ref : en_ul_ref,
                   makenode(en_autocon, -(long) lc_auto, NULL), NULL);
    ref->size = 4;
    ref->signedflag = node->signedflag;
    licm_exp[licm_ntemp] = node;
    licm_tmp[licm_ntemp] = ref;
    licm_ntemp++;
    return inline_copy_expr(ref);
}

static void
licm_hoist_expr(node)
    struct enode   *node;
{
    struct enode   *t;
    int             cost;

    if (node == NULL || inl_leaf(node->nodetype))
        return;
    cost = 0;
    if (natural_size(node) == 4 && licm_inv(node, &cost) && cost > 0) {
        t = licm_temp(inline_copy_expr(node));
        if (t != NULL) {
            *node = *t;
            return;
        }
    }
    /* a store's own target stays: only the address under it moves */
    if (inl_is_store(node->nodetype) && node->v.p[0] != NULL
        && !inl_leaf(node->v.p[0]->nodetype))
        licm_hoist_expr(node->v.p[0]->v.p[0]);
    else
        licm_hoist_expr(node->v.p[0]);
    if (licm_p1(node->nodetype))
        licm_hoist_expr(node->v.p[1]);
}

static void
licm_hoist_stmt(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        licm_hoist_expr(st->exp);
        if (st->stype == st_for) {
            licm_hoist_expr((struct enode *) st->s2);
            licm_hoist_stmt(st->s1);
        }
        else if (st->stype == st_case)
            licm_hoist_stmt(st->s1);
        else {
            licm_hoist_stmt(st->s1);
            licm_hoist_stmt(st->s2);
        }
    }
}

/*
 * Per-iteration reuse: in a loop body, an expression of the same kind
 * that reads only autos the body never stores (the loop counter changes
 * only in the for step) and appears twice or more is computed once at
 * the top of the body: &tris.vertices[i] in Benchwork wipeout's vertex
 * loop was lea / move / asl / add / move at each of its 15 uses.
 * Address arithmetic (a shift or multiply) is enough to count here.
 */
static int      bcse_count[LICM_MAXTEMPS];
static int      bcse_nested;    /* count parts too (function level) */


/* c is a free 68020 index scale for node (shift 1-3, times 2/4/8) */
static int
bcse_scale(node, c)
    struct enode   *node, *c;
{
    if (c == NULL || c->nodetype != en_icon)
        return 0;
    if (node->nodetype == en_lsh)
        return c->v.i >= 1 && c->v.i <= 3;
    return c->v.i == 2 || c->v.i == 4 || c->v.i == 8;
}

static int
bcse_worth(node)
    struct enode   *node;
{
    if (node == NULL || inl_leaf(node->nodetype))
        return 0;
    switch (node->nodetype) {
    case en_lsh: case en_mul: case en_umul:
        /* 68020 indexes by 2, 4 and 8 for nothing: (An,Dn.l*4) */
        if (OPT_REF(OPT_OFF_Cpu020) >= 68020) {
            if (bcse_scale(node, node->v.p[1]))
                return bcse_worth(node->v.p[0]);
            if (node->nodetype != en_lsh && bcse_scale(node, node->v.p[0]))
                return bcse_worth(node->v.p[1]);
        }
        return 1;
    case en_div: case en_udiv: case en_mod: case en_umod:
        return 1;
    }
    return bcse_worth(node->v.p[0])
        || (licm_p1(node->nodetype) && bcse_worth(node->v.p[1]));
}

/* pass 0 counts candidates, pass 1 replaces those seen twice */
static void
bcse_expr(node, pass)
    struct enode   *node;
    int             pass;
{
    int             cost, i;

    if (node == NULL || inl_leaf(node->nodetype))
        return;
    /* x + constant: share x, the constant becomes a displacement */
    if (node->nodetype == en_add && node->v.p[1] != NULL
        && node->v.p[1]->nodetype == en_icon) {
        bcse_expr(node->v.p[0], pass);
        return;
    }
    if (node->nodetype == en_add && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_icon) {
        bcse_expr(node->v.p[1], pass);
        return;
    }
    cost = 0;
    if (natural_size(node) == 4 && bcse_worth(node)
        && licm_inv(node, &cost)) {
        for (i = 0; i < licm_ntemp; i++)
            if (licm_same(licm_exp[i], node))
                break;
        if (pass == 0) {
            if (i == licm_ntemp && licm_ntemp < LICM_MAXTEMPS) {
                licm_exp[licm_ntemp] = inline_copy_expr(node);
                licm_tmp[licm_ntemp] = NULL;
                bcse_count[licm_ntemp++] = 0;
            }
            if (i < licm_ntemp)
                bcse_count[i]++;
            /* a part may repeat where the whole does not */
            if (!bcse_nested)
                return;     /* in a loop body: only the whole */
            bcse_expr(node->v.p[0], pass);
            if (licm_p1(node->nodetype))
                bcse_expr(node->v.p[1], pass);
            return;
        }
        if (i < licm_ntemp && licm_tmp[i] != NULL) {
            *node = *inline_copy_expr(licm_tmp[i]);
            return;
        }
        bcse_expr(node->v.p[0], pass);
        if (licm_p1(node->nodetype))
            bcse_expr(node->v.p[1], pass);
        return;
    }
    if (inl_is_store(node->nodetype) && node->v.p[0] != NULL
        && !inl_leaf(node->v.p[0]->nodetype))
        bcse_expr(node->v.p[0]->v.p[0], pass);
    else
        bcse_expr(node->v.p[0], pass);
    if (licm_p1(node->nodetype))
        bcse_expr(node->v.p[1], pass);
}

static void
bcse_stmt(st, pass)
    struct snode   *st;
    int             pass;
{
    for (; st != NULL; st = st->next) {
        bcse_expr(st->exp, pass);
        if (st->stype == st_for) {
            bcse_expr((struct enode *) st->label, pass);
            bcse_expr((struct enode *) st->s2, pass);
            bcse_stmt(st->s1, pass);
        }
        else if (st->stype == st_case)
            bcse_stmt(st->s1, pass);
        else {
            bcse_stmt(st->s1, pass);
            bcse_stmt(st->s2, pass);
        }
    }
}

/* 1 if c is a subtree of p */
static int
bcse_contains(p, c)
    struct enode   *p, *c;
{
    if (p == NULL || inl_leaf(p->nodetype))
        return 0;
    if (licm_same(p, c))
        return 1;
    return bcse_contains(p->v.p[0], c)
        || (licm_p1(p->nodetype) && bcse_contains(p->v.p[1], c));
}

/*
 * Reuse within the statement list *listp: each expression worth it that
 * appears twice or more and reads only autos the list never stores is
 * computed once into a temporary at its head.  1 if anything changed.
 */
static int
bcse_list(listp, at)
    struct snode  **listp;
    struct snode   *at;
{
    struct snode   *head, *a;
    struct enode   *e, *ref;
    int             i, n;

    licm_nwr = 0;
    licm_ntemp = 0;
    if (*listp == NULL || !licm_wr_stmt(*listp))
        return 0;
    bcse_stmt(*listp, 0);
    n = 0;
    for (i = 0; i < licm_ntemp; i++) {
        int             j;

        if (bcse_count[i] < 2)
            continue;
        for (j = 0; j < licm_ntemp; j++)
            if (j != i && bcse_count[j] >= bcse_count[i]
                && !licm_same(licm_exp[j], licm_exp[i])
                && bcse_contains(licm_exp[j], licm_exp[i]))
                break;
        if (j < licm_ntemp) {
            bcse_count[i] = 0;  /* the larger one covers every use */
            continue;
        }
        if (lc_auto & 1)
            ++lc_auto;
        lc_auto += 4;
        ref = makenode(licm_exp[i]->signedflag ? en_l_ref : en_ul_ref,
                       makenode(en_autocon, -(long) lc_auto, NULL), NULL);
        ref->size = 4;
        ref->signedflag = licm_exp[i]->signedflag;
        licm_tmp[i] = ref;
        n++;
    }
    if (n == 0)
        return 0;
    bcse_stmt(*listp, 1);
    head = *listp;
    for (i = licm_ntemp - 1; i >= 0; i--) {
        if (licm_tmp[i] == NULL)
            continue;
        e = makenode(en_assign, inline_copy_expr(licm_tmp[i]),
                     licm_guard(licm_exp[i]));
        e->size = 4;
        e->signedflag = licm_exp[i]->signedflag;
        a = (struct snode *) xalloc(sizeof(struct snode));
        a->stype = st_expr;
        a->exp = e;
        a->line = at->line;
        a->file = at->file;
        a->next = head;
        a->s1 = a->s2 = NULL;
        a->label = NULL;
        a->value = 0;
        head = a;
    }
    *listp = head;
    return 1;
}

static void
bcse_loop(st)
    struct snode   *st;
{
    (void) bcse_list(&st->s1, st);
}

/*
 * The same across a function's top-level statements: try the rest of
 * the body after each top-level statement in turn (an auto stored early,
 * like Proc_8's Int_Loc = Int_1_Par_Val + 5, is fixed after it), and
 * take the first suffix that has something to share.
 */
static void
bcse_body(body)
    struct snode   *body;
{
    struct snode   *st;
    int             tries;

    tries = 0;
    bcse_nested = 1;
    for (st = body; st != NULL && st->next != NULL && tries < 32;
         st = st->next, tries++)
        if (bcse_list(&st->next, st->next))
            break;
    bcse_nested = 0;
}

/* one loop, its inner loops done: the statements put before it */
/* reads of the auto at off (or overlapping it) in an expression */
static int
licm_rd_expr(node, off, sz)
    struct enode   *node;
    long            off;
    int             sz;
{
    long            o;
    int             n;

    if (node == NULL || inl_leaf(node->nodetype))
        return 0;
    n = 0;
    if (node->nodetype == en_assign && licm_auto_ref(node->v.p[0], &o))
        return licm_rd_expr(node->v.p[1], off, sz);
    if (licm_auto_ref(node, &o) && o < off + sz && off < o + licm_rsz(node))
        n++;
    n += licm_rd_expr(node->v.p[0], off, sz);
    if (licm_p1(node->nodetype))
        n += licm_rd_expr(node->v.p[1], off, sz);
    return n;
}

static int
licm_rd_stmt(st, off, sz)
    struct snode   *st;
    long            off;
    int             sz;
{
    int             n;

    n = 0;
    for (; st != NULL; st = st->next) {
        n += licm_rd_expr(st->exp, off, sz);
        if (st->stype == st_for) {
            n += licm_rd_expr((struct enode *) st->label, off, sz);
            n += licm_rd_expr((struct enode *) st->s2, off, sz);
            n += licm_rd_stmt(st->s1, off, sz);
        }
        else if (st->stype == st_case)
            n += licm_rd_stmt(st->s1, off, sz);
        else {
            n += licm_rd_stmt(st->s1, off, sz);
            n += licm_rd_stmt(st->s2, off, sz);
        }
    }
    return n;
}

/*
 * Find, in a loop body, a statement "v = E" that is the loop's only
 * store to v, where E is invariant and every read of v in the whole
 * function follows it in its own statement list.  Each iteration that
 * reads v has then just set it to the same value, so the store can move
 * to the preheader.
 */
static struct snode *
licm_var_find(st)
    struct snode   *st;
{
    struct snode   *f, *n;
    struct enode   *e;
    long            off;
    int             i, cnt, cost, rd, sz;

    for (; st != NULL; st = st->next) {
        if (st->stype == st_case || st->stype == st_label)
            return NULL;    /* control can enter this list mid-way */
        e = st->exp;
        if (st->stype == st_expr && e != NULL && e->nodetype == en_assign
            && licm_auto_ref(e->v.p[0], &off)
            && e->v.p[0]->nodetype != en_b_ref
            && e->v.p[0]->nodetype != en_ub_ref
            && !licm_near(licm_addr, licm_naddr, off)) {
            sz = licm_rsz(e->v.p[0]);
            cnt = 0;
            for (i = 0; i < licm_nwr; i++)
                if (licm_wr[i] < off + sz && off < licm_wr[i] + licm_wrsz[i]) {
                    if (licm_wr[i] != off || licm_wrsz[i] != sz)
                        cnt = 99;
                    cnt++;
                }
            cost = 0;
            if (cnt == 1 && licm_inv(e->v.p[1], &cost)) {
                rd = 0;
                for (n = st->next; n != NULL; n = n->next)
                    if (n->stype == st_case || n->stype == st_label)
                        break;
                if (n == NULL) {
                    rd = licm_rd_stmt(st->next, off, sz);
                    if (rd > 0 && rd == licm_rd_stmt(licm_root, off, sz))
                        return st;
                }
            }
        }
        if (st->stype == st_for) {
            if ((f = licm_var_find(st->s1)) != NULL)
                return f;
        }
        else if (st->stype != st_case) {
            if ((f = licm_var_find(st->s1)) != NULL)
                return f;
            if ((f = licm_var_find(st->s2)) != NULL)
                return f;
        }
    }
    return NULL;
}

/* stores to the auto at [off, off + sz) in an expression */
static int
cp_st_expr(node, off, sz)
    struct enode   *node;
    long            off;
    int             sz;
{
    long            o;
    int             n;

    if (node == NULL || inl_leaf(node->nodetype))
        return 0;
    n = 0;
    if (inl_is_store(node->nodetype) && licm_auto_ref(node->v.p[0], &o)
        && o < off + sz && off < o + licm_rsz(node->v.p[0]))
        n++;
    n += cp_st_expr(node->v.p[0], off, sz);
    if (licm_p1(node->nodetype))
        n += cp_st_expr(node->v.p[1], off, sz);
    return n;
}

static int
cp_st_stmt(st, off, sz)
    struct snode   *st;
    long            off;
    int             sz;
{
    int             n;

    n = 0;
    for (; st != NULL; st = st->next) {
        n += cp_st_expr(st->exp, off, sz);
        if (st->stype == st_for) {
            n += cp_st_expr((struct enode *) st->label, off, sz);
            n += cp_st_expr((struct enode *) st->s2, off, sz);
            n += cp_st_stmt(st->s1, off, sz);
        }
        else if (st->stype == st_case)
            n += cp_st_stmt(st->s1, off, sz);
        else {
            n += cp_st_stmt(st->s1, off, sz);
            n += cp_st_stmt(st->s2, off, sz);
        }
    }
    return n;
}

/* a label or inline assembler anywhere: leave the function alone */
static int
cp_unsafe(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (st->stype == st_label || st->stype == st_asm)
            return 1;
        if (st->stype != st_case && st->stype != st_for && cp_unsafe(st->s2))
            return 1;
        if (cp_unsafe(st->s1))
            return 1;
    }
    return 0;
}

static void
cp_replace_expr(node, from, to)
    struct enode   *node;
    long            from, to;
{
    long            o;

    if (node == NULL || inl_leaf(node->nodetype))
        return;
    if (licm_auto_ref(node, &o) && o == from) {
        node->v.p[0] = makenode(en_autocon, to, NULL);
        return;
    }
    cp_replace_expr(node->v.p[0], from, to);
    if (licm_p1(node->nodetype))
        cp_replace_expr(node->v.p[1], from, to);
}

static void
cp_replace_stmt(st, from, to)
    struct snode   *st;
    long            from, to;
{
    for (; st != NULL; st = st->next) {
        cp_replace_expr(st->exp, from, to);
        if (st->stype == st_for) {
            cp_replace_expr((struct enode *) st->label, from, to);
            cp_replace_expr((struct enode *) st->s2, from, to);
            cp_replace_stmt(st->s1, from, to);
        }
        else if (st->stype == st_case)
            cp_replace_stmt(st->s1, from, to);
        else {
            cp_replace_stmt(st->s1, from, to);
            cp_replace_stmt(st->s2, from, to);
        }
    }
}

/*
 * Copy propagation: a top-level "v2 = v1" between unaddressed scalar
 * autos of one type, the only store to v2, with every read of v2 after
 * it and no store to v1 after it, makes v2 another name for v1.
 * Dhrystone Func_1's Ch_2_Loc = Ch_1_Loc took a callee-saved register.
 */
static void
copy_prop(body)
    struct snode   *body;
{
    struct snode   *st;
    struct enode   *e;
    long            to, from;
    int             sz, again;

    if (cp_unsafe(body))
        return;
    do {
        again = 0;
        for (st = body; st != NULL; st = st->next) {
            e = st->exp;
            if (st->stype != st_expr || e == NULL
                || e->nodetype != en_assign
                || !licm_auto_ref(e->v.p[0], &from)
                || !licm_auto_ref(e->v.p[1], &to)
                || e->v.p[0]->nodetype != e->v.p[1]->nodetype
                || from == to
                || licm_near(licm_addr, licm_naddr, from)
                || licm_near(licm_addr, licm_naddr, to))
                continue;
            sz = licm_rsz(e->v.p[0]);
            if (cp_st_stmt(body, from, sz) != 1
                || cp_st_stmt(st->next, to, sz) != 0
                || licm_rd_stmt(body, from, sz)
                   != licm_rd_stmt(st->next, from, sz))
                continue;
            cp_replace_stmt(st->next, from, to);
            st->exp = NULL;
            again = 1;
        }
    } while (again);
}

/* copy propagation for a whole function, before inline_offer */
static void
copy_prop_func(stmt)
    struct snode   *stmt;
{
    if (volatile_fn)
        return;
    licm_naddr = 0;
    licm_overflow = 0;
    licm_addr_stmt(stmt);
    if (!licm_overflow)
        copy_prop(stmt);
}

static int
licm_loop(st)
    struct snode   *st;
{
    struct snode   *loop, *head, *tail, *a;
    struct enode   *e;
    int             i;

    licm_nwr = 0;
    licm_ntemp = 0;
    if (!licm_wr_expr(st->exp) || !licm_wr_stmt(st->s1))
        return 0;
    if (st->stype == st_for
        && (!licm_wr_expr((struct enode *) st->label)
            || !licm_wr_expr((struct enode *) st->s2)))
        return 0;
    if (st->stype != st_for && st->s2 != NULL)
        return 0;
    licm_nvar = 0;
    while (licm_nvar < LICM_MAXTEMPS
           && (a = licm_var_find(st->s1)) != NULL) {
        long            off;
        int             j;

        licm_auto_ref(a->exp->v.p[0], &off);
        for (i = j = 0; i < licm_nwr; i++)
            if (licm_wr[i] != off) {
                licm_wrsz[j] = licm_wrsz[i];
                licm_wr[j++] = licm_wr[i];
            }
        licm_nwr = j;
        licm_vst[licm_nvar] = (struct snode *) xalloc(sizeof(struct snode));
        *licm_vst[licm_nvar] = *a;
        licm_nvar++;
        a->exp = NULL;      /* the store moves to the preheader */
    }
    licm_hoist_expr(st->exp);
    if (st->stype == st_for)
        licm_hoist_expr((struct enode *) st->s2);
    licm_hoist_stmt(st->s1);
    if (licm_ntemp == 0 && licm_nvar == 0)
        return 0;
    loop = (struct snode *) xalloc(sizeof(struct snode));
    *loop = *st;
    head = tail = NULL;
    for (i = 0; i < licm_nvar; i++) {
        a = licm_vst[i];
        a->exp->v.p[1] = licm_guard(a->exp->v.p[1]);
        a->next = NULL;
        a->s1 = a->s2 = NULL;
        if (head == NULL)
            head = a;
        else
            tail->next = a;
        tail = a;
    }
    for (i = 0; i < licm_ntemp; i++) {
        e = makenode(en_assign, inline_copy_expr(licm_tmp[i]),
                     licm_guard(licm_exp[i]));
        e->size = 4;
        e->signedflag = licm_exp[i]->signedflag;
        a = (struct snode *) xalloc(sizeof(struct snode));
        a->stype = st_expr;
        a->exp = e;
        a->line = st->line;
        a->file = st->file;
        a->next = NULL;
        a->s1 = a->s2 = NULL;
        a->label = NULL;
        a->value = 0;
        if (head == NULL)
            head = a;
        else
            tail->next = a;
        tail = a;
    }
    /* the loop's own node becomes the first new statement */
    tail->next = loop;
    *st = *head;
    return licm_ntemp + licm_nvar;
}

static void
licm_stmts(st)
    struct snode   *st;
{
    int             n;

    for (; st != NULL; st = st->next) {
        if (st->stype == st_case) {
            licm_stmts(st->s1);
            continue;
        }
        licm_stmts(st->s1);
        if (st->stype != st_for)
            licm_stmts(st->s2);
        if (st->stype == st_while || st->stype == st_for
            || st->stype == st_do) {
            bcse_loop(st);
            /* past the new statements to the loop, done */
            for (n = licm_loop(st); n > 0; n--)
                st = st->next;
        }
    }
}

/*
 * a = x / y; b = x % y;  ->  a = x / y; b = x - a * y;
 * (x, y and a unaddressed 32-bit autos or constants, a neither x nor y,
 * the two statements next to each other): one divide instead of two.
 */
static int
dm_leaf(node)
    struct enode   *node;
{
    long            off;

    if (node == NULL)
        return 0;
    if (node->nodetype == en_icon)
        return 1;
    return (node->nodetype == en_l_ref || node->nodetype == en_ul_ref)
        && licm_auto_ref(node, &off)
        && !licm_near(licm_addr, licm_naddr, off);
}

static int
dm_div_assign(e, a, div)
    struct enode   *e, **a, **div;
{
    long            off;

    if (e == NULL || e->nodetype != en_assign
        || !licm_auto_ref(e->v.p[0], &off)
        || (e->v.p[0]->nodetype != en_l_ref
            && e->v.p[0]->nodetype != en_ul_ref)
        || licm_near(licm_addr, licm_naddr, off))
        return 0;
    *a = e->v.p[0];
    *div = e->v.p[1];
    return 1;
}

static void
divmod_stmts(st)
    struct snode   *st;
{
    struct enode   *a, *div, *b, *mod, *e;
    long            ao, xo, yo;
    int             mt;

    for (; st != NULL; st = st->next) {
        if (st->stype == st_case) {
            divmod_stmts(st->s1);
            continue;
        }
        divmod_stmts(st->s1);
        if (st->stype != st_for)
            divmod_stmts(st->s2);
        if (st->stype != st_expr || st->next == NULL
            || st->next->stype != st_expr
            || !dm_div_assign(st->exp, &a, &div)
            || !dm_div_assign(st->next->exp, &b, &mod))
            continue;
        if (div->nodetype == en_div)
            mt = en_mod;
        else if (div->nodetype == en_udiv)
            mt = en_umod;
        else
            continue;
        if (mod->nodetype != mt
            || !dm_leaf(div->v.p[0]) || !dm_leaf(div->v.p[1])
            || !licm_same(div->v.p[0], mod->v.p[0])
            || !licm_same(div->v.p[1], mod->v.p[1])
            || div->v.p[0]->nodetype == en_icon)
            continue;
        (void) licm_auto_ref(a, &ao);
        if (licm_auto_ref(div->v.p[0], &xo) && xo > ao - 4 && xo < ao + 4)
            continue;
        if (licm_auto_ref(div->v.p[1], &yo) && yo > ao - 4 && yo < ao + 4)
            continue;
        if (div->v.p[1]->nodetype == en_icon && div->v.p[1]->v.i == 0)
            continue;
        e = makenode(en_mul,
                     inline_copy_expr(a), inline_copy_expr(div->v.p[1]));
        e->size = mod->size;
        e->signedflag = mod->signedflag;
        e = makenode(en_sub,
                     inline_copy_expr(div->v.p[0]), e);
        e->size = mod->size;
        e->signedflag = mod->signedflag;
        st->next->exp->v.p[1] = e;
        st = st->next;
    }
}

/*
 * Side-effect-free functions and && / || operand order.
 *
 * A function is recorded as pure when its body stores only its own
 * unaddressed autos, calls only pure functions, and has no loop, label,
 * goto or inline assembler (so a call always returns, and skipping one
 * changes nothing).  It may read memory and may divide: a call skipped
 * cannot fault, and one made where the source made it is unchanged.
 *
 * In a && b and a || b, when a holds a call but is pure, and b is cheap and cannot fault (constants, autos and
 * globals read directly, arithmetic without division, comparisons), b
 * is tested first: the value is the same and a often goes untested.
 * Benchwork backdrop's  y > ridge(...) && y < horizon  skips ridge() on
 * every water row.
 */
#define PURE_MAX 256
static char    *pure_name[PURE_MAX];
static int      npure;

static int
pure_known(name)
    char           *name;
{
    int             i;

    if (name == NULL)
        return 0;
    for (i = 0; i < npure; i++)
        if (strcmp(pure_name[i], name) == 0)
            return 1;
    return 0;
}

/* no stores but to unaddressed autos, calls only to pure functions */
static int
pure_expr(node)
    struct enode   *node;
{
    long            off;

    if (node == NULL)
        return 1;
    switch (node->nodetype) {
    case en_asm:
        return 0;
    case en_fcall:
        if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon
            || !pure_known(node->v.p[0]->v.sp))
            return 0;
        return pure_expr(node->v.p[1]);
    }
    if (inl_leaf(node->nodetype))
        return 1;
    if (inl_is_store(node->nodetype)
        && (!licm_auto_ref(node->v.p[0], &off)
            || licm_near(licm_addr, licm_naddr, off)))
        return 0;
    if (!pure_expr(node->v.p[0]))
        return 0;
    return !licm_p1(node->nodetype) || pure_expr(node->v.p[1]);
}

static int
pure_stmts(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        switch (st->stype) {
        case st_while: case st_for: case st_do: case st_goto:
        case st_label: case st_asm:
            return 0;
        }
        if (!pure_expr(st->exp))
            return 0;
        if (st->stype == st_case) {
            if (!pure_stmts(st->s1))
                return 0;
        }
        else if (!pure_stmts(st->s1) || !pure_stmts(st->s2))
            return 0;
    }
    return 1;
}

/*
 * Const functions: pure, and reading nothing but their own autos and
 * parameters (no memory a loop could change), dividing only by nonzero
 * constants (a call moved ahead of a loop cannot fault).  hash8() in
 * Benchwork backdrop: hash8(y) moves out of the pixel loop.
 */
static char    *const_name[PURE_MAX];
static int      nconst;

static int
const_known(name)
    char           *name;
{
    int             i;

    if (name == NULL)
        return 0;
    for (i = 0; i < nconst; i++)
        if (strcmp(const_name[i], name) == 0)
            return 1;
    return 0;
}

static int
const_expr(node)
    struct enode   *node;
{
    struct enode   *d;

    if (node == NULL)
        return 1;
    switch (node->nodetype) {
    case en_fcall:
        if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon
            || !const_known(node->v.p[0]->v.sp))
            return 0;
        return node->v.p[1] == NULL || const_expr(node->v.p[1]->v.p[0]);
    case en_b_ref: case en_ub_ref: case en_w_ref: case en_uw_ref:
    case en_l_ref: case en_ul_ref:
        return node->v.p[0] != NULL && node->v.p[0]->nodetype == en_autocon;
    case en_ll_ref: case en_ull_ref: case en_m_ref: case en_f_ref:
    case en_d_ref: case en_asm: case en_tempref:
        return 0;
    case en_div: case en_udiv: case en_mod: case en_umod:
        d = node->v.p[1];
        if (d == NULL || d->nodetype != en_icon || d->v.i == 0)
            return 0;
        break;
    }
    if (inl_leaf(node->nodetype))
        return node->nodetype != en_nacon && node->nodetype != en_labcon;
    if (!const_expr(node->v.p[0]))
        return 0;
    return !licm_p1(node->nodetype) || const_expr(node->v.p[1]);
}

static int
const_stmts(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (!const_expr(st->exp))
            return 0;
        if (st->stype == st_case) {
            if (!const_stmts(st->s1))
                return 0;
        }
        else if (st->stype != st_for
                 && (!const_stmts(st->s1) || !const_stmts(st->s2)))
            return 0;
    }
    return 1;
}

/* 1 for a costly expression: one with a call */
static int
costly_expr(node)
    struct enode   *node;
{
    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_fcall:
        return 1;
    }
    if (inl_leaf(node->nodetype))
        return 0;
    return costly_expr(node->v.p[0])
        || (licm_p1(node->nodetype) && costly_expr(node->v.p[1]));
}

/* cheap, no side effect, cannot fault */
static int
safe_expr(node)
    struct enode   *node;
{
    struct enode   *a;

    if (node == NULL)
        return 0;
    switch (node->nodetype) {
    case en_icon:
        return 1;
    case en_b_ref: case en_ub_ref: case en_w_ref: case en_uw_ref:
    case en_l_ref: case en_ul_ref:
        a = node->v.p[0];
        return a != NULL && (a->nodetype == en_autocon
                             || a->nodetype == en_nacon
                             || a->nodetype == en_labcon);
    case en_cbl: case en_cwl: case en_cbw: case en_uminus:
    case en_compl: case en_not:
        return safe_expr(node->v.p[0]);
    case en_add: case en_uadd: case en_sub: case en_usub:
    case en_and: case en_or: case en_xor:
    case en_eq: case en_ne: case en_lt: case en_le: case en_gt:
    case en_ge: case en_ult: case en_ule: case en_ugt: case en_uge:
    case en_land: case en_lor:
        return node->size != 8 && safe_expr(node->v.p[0])
            && safe_expr(node->v.p[1]);
    }
    return 0;
}

static void
order_expr(node)
    struct enode   *node;
{
    struct enode   *t;

    if (node == NULL || inl_leaf(node->nodetype))
        return;
    order_expr(node->v.p[0]);
    if (licm_p1(node->nodetype))
        order_expr(node->v.p[1]);
    if ((node->nodetype == en_land || node->nodetype == en_lor)
        && costly_expr(node->v.p[0]) && pure_expr(node->v.p[0])
        && safe_expr(node->v.p[1])) {
        t = node->v.p[0];
        node->v.p[0] = node->v.p[1];
        node->v.p[1] = t;
    }
}

static void
order_stmts(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        order_expr(st->exp);
        if (st->stype == st_for) {
            order_expr((struct enode *) st->label);
            order_expr((struct enode *) st->s2);
            order_stmts(st->s1);
        }
        else if (st->stype == st_case)
            order_stmts(st->s1);
        else {
            order_stmts(st->s1);
            order_stmts(st->s2);
        }
    }
}

void
licm_func(sp, stmt)
    SYM            *sp;
    struct snode   *stmt;
{
    if (volatile_fn) {
        volatile_fn = 0;    /* the next function starts clean */
        return;
    }
    licm_naddr = 0;
    licm_overflow = 0;
    licm_root = stmt;
    licm_addr_stmt(stmt);
    if (licm_overflow)
        return;
    divmod_stmts(stmt);
    order_stmts(stmt);
    licm_stmts(stmt);
    if (!cp_unsafe(stmt))
        bcse_body(stmt);
    if (sp != NULL && npure < PURE_MAX && pure_stmts(stmt)) {
        int             saveg;

        saveg = global_flag;
        global_flag = 1;
        pure_name[npure++] = litlate(sp->name);
        if (nconst < PURE_MAX && const_stmts(stmt)
            && sp->tp != NULL && sp->tp->btp != NULL
            && sp->tp->btp->size <= 4)
            const_name[nconst++] = pure_name[npure - 1];
        global_flag = saveg;
    }
}

struct snode   *
inline_copy_for_call(stmt)
    struct snode   *stmt;
{
    int             saveg;
    struct snode   *n;

    saveg = global_flag;
    global_flag = 1;
    n = inline_copy_stmt(stmt);
    global_flag = saveg;
    return n;
}

void
funcbody(sp)

/*
 * funcbody starts with the current symbol being either the first parameter
 * id or the begin for the local block. If begin is the current symbol then
 * funcbody assumes that the function has no parameters.
 */
    SYM            *sp;
{
    char           *names[MAX_FUNCPARMS];
    int             nparms, i;
    SYM            *sp1, *makeint();
    extern int      func_ret_value;

    ++in_function;

#ifdef  GENERATE_DBX
    dbx_line();
#endif
    if (autohead != NULL) {
        genstmt(autohead);
        autohead = autotail = NULL;
        flush_peep();
    }
#ifdef  GENERATE_DBX
    dbx_line();
#endif

    maxparmsize = 0;

    lastfunc = sp;      /* Save the last function type */
    func_ret_value = 0;
    padstr(__funcbuf, lastfunc->name);

    nparms = 0;

    /*
     * ANSI parameter list may already have been parsed in decl2() when the
     * declarator saw `(type ...)`.  In that case lst is filled and lastst is
     * `{` or `;` - do not call declproto again.
     */
    if (sp->tp->lst.head != NULL
        && (lastst == begin || lastst == semicolon)) {
        param_layout(sp);
    }
    else if (castbegin(lastst)) {
        proto_ellipsis = 0;
        if (in_function > 1)
            declproto(&(sp->tp->lst), NULL );
        else
            declproto(&(sp->tp->lst), &lsyms );
        if (proto_ellipsis)
            sp->tp->qualifiers |= QUAL_VARIADIC;
        needpunc(closepa);
        param_layout(sp);
    }
    else if (lastst == id) {/* declare parameters */
        while (lastst == id) {
            names[nparms++] = litlate(lastid);
            getsym();
            if (lastst == comma)
                getsym();
            else
                break;
        }
        needpunc(closepa);
        dodecl(sc_member);  /* declare parameters */
        for (i = 0; i < nparms; ++i) {
            if ((sp1 = search(names[i], lsyms.head)) == NULL)
                sp1 = makeint(names[i]);
            if (search(names[i], sp->tp->lst.head) == NULL)
                insert(copysym(sp1), &sp->tp->lst);
        }
        param_layout(sp);
    }
    if (lastst == semicolon) {
        getsym();
        sp->tp->type = bt_func; /* Function prototype */
        sp->storage_class = sc_external;
        sp->storage_type = sc_external;
        if (in_function == 1) {
            nl();
            lc_auto = 0;
            lsyms.head = lsyms.tail = NULL;
        }
    }
    else if (lastst != begin)
        error(ERR_BLOCK, NULL);
    else {
        int save_flag = global_flag;
        int deferred;

/* TODO
   If we're generating a prototype file, output this function's prototype here.
*/
        deferred = defer_begin(sp);
        global_flag = 0;
        block(sp);
        funcbottom();
        global_flag = save_flag;
        if (deferred)
            defer_end(sp);
    }
    --in_function;
}

/*
 * Unused static functions.  C compilers drop a static function nothing
 * refers to; headers are full of static inline helpers (Mbed TLS), and
 * emitting them all costs code and pulls in references to functions the
 * build does not have.  Each static function definition is generated
 * into one scratch file; static_ref() records the names expressions
 * use; at the end of the file defer_flush() copies out the referenced
 * ones.  A reference from a dropped function still counts, which only
 * keeps a little dead code.
 */
struct dfn {
    struct dfn     *next;
    char           *name;
    long            start;
    long            end;
    long            stub_beg;   /* its _name stub (RegArgs fn_auto_ra), */
    long            stub_end;   /* dropped if nothing printed _name */
    int             endseg;     /* section the function's text ends in */
};

#define SREF_HASH 256

static FILE      *def_fp = NULL;
static struct dfn *def_head = NULL, *def_tail = NULL;
static FILE      *def_saved_out;
static int        def_saved_seg;
static struct dfn *sref_tab[SREF_HASH];

extern int      seg_get(), seg_none(), seg_code();
extern void     cseg();
extern void     seg_set();

static int
sref_hash(name)
    char           *name;
{
    unsigned        h;

    h = 0;
    while (*name)
        h = h * 31 + (unsigned char) *name++;
    return (int) (h % SREF_HASH);
}

static char *
heap_str(s)
    char           *s;
{
    char           *p;

    p = (char *) malloc(strlen(s) + 1);
    if (p != NULL)
        strcpy(p, s);
    return p;
}

void
static_ref(name)
    char           *name;
{
    struct dfn     *r;
    int             h;

    if (name == NULL)
        return;
    h = sref_hash(name);
    for (r = sref_tab[h]; r != NULL; r = r->next)
        if (strcmp(r->name, name) == 0)
            return;
    r = (struct dfn *) malloc(sizeof(struct dfn));
    if (r == NULL)
        return;
    r->name = heap_str(name);
    r->next = sref_tab[h];
    sref_tab[h] = r;
}

extern long     ra_stub_beg, ra_stub_end;

/* _name of a register-argument static function was printed */
void
ra_stub_ref(name)
    char           *name;
{
    char            buf[256];

    if (name == NULL || strlen(name) > sizeof(buf) - 2)
        return;
    buf[0] = '\001';
    strcpy(buf + 1, name);
    static_ref(buf);
}

static int
static_used(name)
    char           *name;
{
    struct dfn     *r;

    for (r = sref_tab[sref_hash(name)]; r != NULL; r = r->next)
        if (strcmp(r->name, name) == 0)
            return 1;
    return 0;
}

static int
defer_begin(sp)
    SYM            *sp;
{
    if (sp->storage_class != sc_static || in_function != 1
        || Options.List || output == NULL)
        return 0;
    if (def_fp == NULL) {
        def_fp = tmpfile();
        if (def_fp == NULL)
            return 0;
    }
    if (autohead != NULL)       /* pending file-scope inits stay in place */
        return 0;
    fseek(def_fp, 0L, SEEK_END);
    ra_stub_beg = ra_stub_end = -1L;
    def_saved_out = output;
    def_saved_seg = seg_get();
    output = def_fp;
    /*
     * The text starts in CODE (defer_flush puts it there): with no
     * SECTION line of its own, consecutive kept functions share one
     * hunk.  seg_none() here gave every static function its own
     * SECTION, and A68k a hunk each (159 in psa_crypto.o, past
     * ALink's 16-hunk-per-unit library limit).
     */
    seg_set(seg_code());
    return 1;
}

static void
defer_end(sp)
    SYM            *sp;
{
    struct dfn     *d;
    long            start;

    flush_peep();
    fflush(def_fp);
    start = def_tail != NULL ? def_tail->end : 0L;
    d = (struct dfn *) malloc(sizeof(struct dfn));
    if (d != NULL)
        d->endseg = seg_get();
    output = def_saved_out;
    seg_set(def_saved_seg);
    if (d == NULL)
        return;
    d->next = NULL;
    d->name = heap_str(sp->name);
    d->start = start;
    d->end = ftell(def_fp);
    d->stub_beg = ra_stub_beg;
    d->stub_end = ra_stub_end;
    ra_stub_beg = ra_stub_end = -1L;
    if (def_tail == NULL)
        def_head = d;
    else
        def_tail->next = d;
    def_tail = d;
}

static void
defer_copy(from, to)
    long            from;
    long            to;
{
    char            buf[512];
    long            left;
    size_t          k;

    fseek(def_fp, from, SEEK_SET);
    for (left = to - from; left > 0; left -= (long) k) {
        k = fread(buf, 1, left > (long) sizeof(buf)
                  ? sizeof(buf) : (size_t) left, def_fp);
        if (k == 0)
            break;
        fwrite(buf, 1, k, output);
    }
}

void
defer_flush()
{
    struct dfn     *d, *n;
    char            buf[256];
    size_t          k;
    int             stub;

    if (def_fp == NULL)
        return;
    for (d = def_head; d != NULL; d = n) {
        n = d->next;
        if (d->name == NULL || static_used(d->name)) {
            cseg();                 /* SECTION only if not already CODE */
            stub = 1;
            if (d->name != NULL && d->stub_beg >= d->start
                && d->stub_end > d->stub_beg && d->stub_end <= d->end
                && strlen(d->name) < sizeof(buf) - 2) {
                buf[0] = '\001';
                strcpy(buf + 1, d->name);
                stub = static_used(buf);
            }
            if (stub)
                defer_copy(d->start, d->end);
            else {
                defer_copy(d->start, d->stub_beg);
                defer_copy(d->stub_end, d->end);
            }
            seg_set(d->endseg);     /* where the copied text left it */
        }
        free(d->name);
        free(d);
    }
    fclose(def_fp);
    def_fp = NULL;
    def_head = def_tail = NULL;
    for (k = 0; k < SREF_HASH; k++) {
        while (sref_tab[k] != NULL) {
            d = sref_tab[k];
            sref_tab[k] = d->next;
            free(d->name);
            free(d);
        }
    }
}

SYM            *
makeint(name)
    char           *name;
{
    SYM            *sp;
    TYP            *tp;

    sp = (SYM *) xalloc(SZ_SYM);
    tp = (TYP *) xalloc(SZ_TYP);
    tp->type = bt_long;
    tp->size = 4;
    tp->btp = NULL;
    tp->lst.head = NULL;
    tp->sname = NULL;
    sp->name = name;
    sp->storage_class = sc_auto;
    sp->tp = tp;
    insert(sp, &lsyms);
    return sp;
}

void
check_table(head)
    SYM            *head;
{
    char           *err_fmt;

    err_fmt = (char *) "*** UNDEFINED LABEL - %s\n";
    while (head != NULL) {
        if (head->storage_class == sc_ulabel) {
            if (Options.List) {
                fprintf( list, err_fmt, head->name );
            }
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, err_fmt, head->name );
#endif
        }
        head = head->next;
    }
}

/*
 * Deferred functions.  A function that calls something not yet
 * defined is parsed but not generated: its local heap (trees, local
 * symbols, types) is kept whole, so a function defined later in the
 * file can still be inlined into it.  They are generated in order at
 * the end of the file, or as soon as the heaps kept pass
 * fdefer_budget bytes (-defer=KB; -defer=0 turns this off).  Only the
 * compiler's memory grows: the code is the same size or smaller.
 */
long            fdefer_budget = 128L * 1024L;

struct fdefer {
    struct fdefer  *next;
    SYM            *sp;
    struct snode   *stmt;
    char           *blk;
    long            bsize, bindx, bytes;
    int             lc_auto, maxparmsize, func_ret_value, volatile_fn;
    TABLE           lsyms, labsyms;
    int             nranges, expr_id;
    long           *rlo, *rhi;
    int            *rex;
};

extern void     local_take(), local_give();
extern long     local_bytes();
extern int      func_ret_value;

static struct fdefer *fd_head = NULL, *fd_tail = NULL, *fd_cur = NULL;
static long     fd_bytes = 0;
static int      fd_pending = 0;

/* a direct call to a function the inliner does not know (yet) */
static int
fd_calls_expr(node)
    struct enode   *node;
{
    struct enode   *chain;

    if (node == NULL || inl_leaf(node->nodetype))
        return 0;
    if (node->nodetype == en_fcall && node->v.p[0] != NULL
        && node->v.p[0]->nodetype == en_nacon
        && node->v.p[0]->v.sp != NULL
        && inl_find(node->v.p[0]->v.sp) == NULL)
        return 1;
    if (node->nodetype == en_info) {
        for (chain = node->v.p[0]; chain != NULL; chain = chain->v.p[1])
            if (fd_calls_expr(chain->v.p[0]))
                return 1;
        return 0;
    }
    if (node->nodetype == en_m_ref)
        return fd_calls_expr(node->v.p[0]);
    return fd_calls_expr(node->v.p[0]) || fd_calls_expr(node->v.p[1]);
}

static int
fd_calls_stmt(st)
    struct snode   *st;
{
    for (; st != NULL; st = st->next) {
        if (st->stype == st_goto || st->stype == st_label
            || st->stype == st_comment || st->stype == st_stabn
            || st->stype == st_stabs)
            continue;
        if (st->stype == st_asm)
            return 0;
        if (fd_calls_expr(st->exp))
            return 1;
        if (st->stype == st_for) {
            if (fd_calls_expr((struct enode *) st->label)
                || fd_calls_expr((struct enode *) st->s2)
                || fd_calls_stmt(st->s1))
                return 1;
        }
        else if (st->stype == st_case) {
            if (fd_calls_stmt(st->s1))
                return 1;
        }
        else {
            if (fd_calls_stmt(st->s1))
                return 1;
            if (st->s2 != NULL && st->stype != st_switch
                && fd_calls_stmt(st->s2))
                return 1;
        }
    }
    return 0;
}

static int
fdefer_ok(sp, stmt)
    SYM            *sp;
    struct snode   *stmt;
{
    return fdefer_budget > 0 && Options.Optimize && !Options.Debug
        && !Options.List && !Options.Stack && output != NULL
        && in_function == 1 && sp != NULL
        && (sp->storage_class == sc_global
            || sp->storage_class == sc_external) && fd_calls_stmt(stmt);
}

/* block(): keep the parsed function for later */
static void
fdefer_hold(sp, stmt)
    SYM            *sp;
    struct snode   *stmt;
{
    struct fdefer  *d;
    int             i;

    d = (struct fdefer *) malloc(sizeof(struct fdefer));
    if (d == NULL)
        return;
    d->next = NULL;
    d->sp = sp;
    d->stmt = stmt;
    d->lc_auto = (int) lc_auto;
    d->maxparmsize = maxparmsize;
    d->func_ret_value = func_ret_value;
    d->volatile_fn = volatile_fn;
    d->nranges = inl_nranges;
    d->expr_id = inl_expr_id;
    d->rlo = d->rhi = NULL;
    d->rex = NULL;
    if (inl_nranges > 0) {
        d->rlo = (long *) malloc(sizeof(long) * (unsigned) inl_nranges);
        d->rhi = (long *) malloc(sizeof(long) * (unsigned) inl_nranges);
        d->rex = (int *) malloc(sizeof(int) * (unsigned) inl_nranges);
        if (d->rlo == NULL || d->rhi == NULL || d->rex == NULL) {
            free((char *) d->rlo);
            free((char *) d->rhi);
            free((char *) d->rex);
            free((char *) d);
            return;
        }
        for (i = 0; i < inl_nranges; i++) {
            d->rlo[i] = inl_range_lo[i];
            d->rhi[i] = inl_range_hi[i];
            d->rex[i] = inl_range_expr[i];
        }
    }
    fd_cur = d;
    fd_pending = 1;
    volatile_fn = 0;    /* the next function starts clean */
}

/* generate every function held, in order */
void
fdefer_flush()
{
    struct fdefer  *d, *n;
    SYM            *s_last;
    TABLE           s_lsyms, s_labsyms;
    char           *s_blk;
    long            s_bsize, s_bindx;
    int             s_lc, s_mp, s_rv, s_vf, i;

    if (fd_head == NULL)
        return;
    s_last = lastfunc;
    s_lc = (int) lc_auto;
    s_mp = maxparmsize;
    s_rv = func_ret_value;
    s_vf = volatile_fn;
    s_lsyms = lsyms;
    s_labsyms = labsyms;
    local_take(&s_blk, &s_bsize, &s_bindx);
    for (d = fd_head; d != NULL; d = n) {
        n = d->next;
        local_give(d->blk, d->bsize, d->bindx);
        lsyms = d->lsyms;
        labsyms = d->labsyms;
        lastfunc = d->sp;
        lc_auto = d->lc_auto;
        maxparmsize = d->maxparmsize;
        func_ret_value = d->func_ret_value;
        volatile_fn = d->volatile_fn;
        inl_nranges = d->nranges;
        inl_expr_id = d->expr_id;
        for (i = 0; i < d->nranges; i++) {
            inl_range_lo[i] = d->rlo[i];
            inl_range_hi[i] = d->rhi[i];
            inl_range_expr[i] = d->rex[i];
        }
        cseg();
        gen_func_lab(d->sp);
        if (!fatal) {
            inline_expand_more(d->stmt);
            licm_func(d->sp, d->stmt);
            genfunc(d->stmt);
        }
        func_final_flush = 1;
        flush_peep();
        nl();
        lc_auto = 0;
        release_local();
        free((char *) d->rlo);
        free((char *) d->rhi);
        free((char *) d->rex);
        free((char *) d);
    }
    fd_head = fd_tail = NULL;
    fd_bytes = 0;
    local_give(s_blk, s_bsize, s_bindx);
    lsyms = s_lsyms;
    labsyms = s_labsyms;
    lastfunc = s_last;
    lc_auto = s_lc;
    maxparmsize = s_mp;
    func_ret_value = s_rv;
    volatile_fn = s_vf;
}

extern int      lc_complit;

void
funcbottom()
{
    nl();
    check_table(labsyms.head);
    lc_auto = 0;
    if (Options.List)
        fprintf( list, "\n\n*** local symbol table ***\n\n" );
    list_table(&lsyms, 0);
    if (Options.List)
        fprintf( list, "\n\n\n" );
    if (fd_pending) {
        fd_pending = 0;
        fd_cur->lsyms = lsyms;
        fd_cur->labsyms = labsyms;
        local_take(&fd_cur->blk, &fd_cur->bsize, &fd_cur->bindx);
        lsyms.head = lsyms.tail = NULL;
        labsyms.head = labsyms.tail = NULL;
        fd_cur->bytes = local_bytes(fd_cur->blk);
        if (fd_tail == NULL)
            fd_head = fd_cur;
        else
            fd_tail->next = fd_cur;
        fd_tail = fd_cur;
        fd_bytes += fd_cur->bytes;
        fd_cur = NULL;
        if (fd_bytes > fdefer_budget)
            fdefer_flush();     /* over budget: generate them all now */
        return;
    }
    release_local();    /* release local symbols */
}

/*
 * A float parameter arrives as a double (Decl.c).  In the body its name
 * is a float local, set on entry: the double had more precision than C
 * allows (sinf((i + .5) * k)), &x pointed at a double and sizeof(x) was 8.
 */
static void
float_params(fn)
    SYM            *fn;
{
    SYM            *p, *lsp;
    TYP            *tp;
    struct enode   *to, *from;
    struct snode   *s;
    extern TYP     *asforcefit(), *deref(), *maketype();
    extern SYM     *search();
    extern char    *xalloc();
    extern struct enode *makenode();

    for (p = fn->tp->lst.head; p != NULL; p = p->next) {
        if (p->tp == NULL || p->tp->type != bt_double || !p->tp->kr_func
            || p->name == NULL
            || (lsp = search(p->name, lsyms.head)) == NULL)
            continue;
        from = makenode(en_autocon, p->value.i, NULL);
        (void) deref(&from, p->tp);
        lc_auto = ((lc_auto + 1) & ~1) + 4;
        tp = maketype(bt_float, 4);
        tp->qualifiers = p->tp->qualifiers;
        lsp->tp = tp;
        lsp->value.i = -(long) lc_auto;
        lsp->storage_class = sc_auto;
        lsp->storage_type = sc_auto;
        to = makenode(en_autocon, lsp->value.i, NULL);
        (void) deref(&to, tp);
        (void) asforcefit(&to, tp, &from, p->tp);
        s = (struct snode *) xalloc(sizeof(struct snode));
        memset((char *) s, 0, sizeof(struct snode));
        s->stype = st_expr;
        s->exp = makenode(en_assign, to, from);
        addauto(s);
    }
}

/*
 * Move the shared area of local structs, unions and arrays (AC_AGG_BIAS
 * offsets, see declare()) to just below the scalars, base bytes from
 * the frame pointer.  Every frame address in the function is an
 * en_autocon in its statements; a node reached twice is left alone the
 * second time, since its offset no longer carries the bias.
 */
static void
agg_rebase_expr(node, base)
    struct enode   *node;
    long            base;
{
    while (node != NULL) {
        switch (node->nodetype) {
        case en_autocon:
            if (node->v.i <= -AC_AGG_BIAS / 2)
                node->v.i += AC_AGG_BIAS - base;
            return;
        case en_icon:
        case en_labcon:
        case en_tempref:
        case en_nacon:
        case en_fcon:
            return;
        default:
            agg_rebase_expr(node->v.p[0], base);
            node = node->v.p[1];
            break;
        }
    }
}

static void
agg_rebase_stmt(stmt, base)
    struct snode   *stmt;
    long            base;
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (stmt->stype == st_asm || stmt->stype == st_comment
            || stmt->stype == st_stabs || stmt->stype == st_stabn)
            continue;
        agg_rebase_expr(stmt->exp, base);
        if (stmt->stype == st_for) {
            agg_rebase_expr((struct enode *) stmt->label, base);
            agg_rebase_stmt(stmt->s1, base);
            agg_rebase_expr((struct enode *) stmt->s2, base);
        }
        else if (stmt->stype == st_case)
            agg_rebase_stmt(stmt->s1, base);
        else {
            agg_rebase_stmt(stmt->s1, base);
            agg_rebase_stmt(stmt->s2, base);
        }
    }
}

void
block(sp)
    SYM            *sp;
{
    struct snode   *stmt;

    needpunc(begin);

    lc_complit = 0;
    lc_agg = lc_agg_max = 0;
    float_params(sp);
    dodecl(sc_auto);
    lc2_auto = lc_base = lc_auto;
    if (lc_complit > lc2_auto)
        lc2_auto = lc_complit;

    stmt = compound(FALSE);

    stmt = joinsnode(autohead, stmt);

    autohead = autotail = NULL;

    if (lc2_auto > lc_auto)
        lc_auto = lc2_auto;
    if (lc_complit > lc_auto)
        lc_auto = lc_complit;

    /* the shared area goes below the scalars */
    if (lc_agg_max > 0) {
        lc_auto = (lc_auto + 3) & ~3;
        agg_rebase_stmt(stmt, (long) lc_auto);
        lc_auto += lc_agg_max;
    }
    lc_agg = lc_agg_max = 0;

    if (!fatal && Options.Optimize) {
        inline_expand(stmt);
        copy_prop_func(stmt);   /* before the inliner keeps a copy */
        inline_offer(sp, stmt);
        if (fdefer_ok(sp, stmt)) {
            fdefer_hold(sp, stmt);
            if (fd_pending) {
                getsym();
                return;
            }
        }
    }

    cseg();

    gen_func_lab(sp);

#if 0
    if (sp->storage_class == sc_static) {
        if (sp->value.i > 0)
            gen_label(sp->value.i);
        else
            error( ERR_SYNTAX, "invalid static declaration" );
    }
#endif

    if (!fatal) {
        if (Options.Optimize)
            licm_func(sp, stmt);
        genfunc(stmt);
    }

    func_final_flush = 1;   /* its literals follow it (PeepGen) */
    flush_peep();

    getsym();
}
