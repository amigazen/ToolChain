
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
        sp1->value.i = base;
        *poffsetp = base + size;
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
    use_ra = fn_uses_regargs(fn);
    if (use_ra)
        lc_auto = 0;
    if (fn == NULL || fn->tp == NULL)
        return;
    for (sp1 = fn->tp->lst.head; sp1 != NULL; sp1 = sp1->next) {
        if (use_ra && ra_for_param(fn->tp, sp1) != RA_STACK)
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
inline_expr_cost(node, pcalls)
    struct enode   *node;
    int            *pcalls;
{
    int             n;

    if (node == NULL)
        return 0;
    n = 1;
    if (node->nodetype == en_fcall)
        *pcalls += 1;
    switch (node->nodetype) {
    case en_icon:
    case en_labcon:
    case en_autocon:
    case en_nacon:
    case en_fcon:
    case en_tempref:
        return n;
    default:
        n += inline_expr_cost(node->v.p[0], pcalls);
        n += inline_expr_cost(node->v.p[1], pcalls);
        return n;
    }
}

static int
inline_stmt_ok(stmt, pcost, pcalls)
    struct snode   *stmt;
    int            *pcost;
    int            *pcalls;
{
    while (stmt != NULL) {
        if (stmt->stype == st_while || stmt->stype == st_for
            || stmt->stype == st_do || stmt->stype == st_switch
            || stmt->stype == st_goto || stmt->stype == st_asm)
            return 0;
        *pcost += 1;
        *pcost += inline_expr_cost(stmt->exp, pcalls);
        if (stmt->s1 != NULL && !inline_stmt_ok(stmt->s1, pcost, pcalls))
            return 0;
        /* default: s2 is the flag (snode *)1, not a statement. */
        if (stmt->s2 != NULL && stmt->stype != st_for
            && stmt->stype != st_case
            && !inline_stmt_ok(stmt->s2, pcost, pcalls))
            return 0;
        stmt = stmt->next;
    }
    return 1;
}

static int
inline_fcall_ok(node, self)
    struct enode   *node;
    char           *self;
{
    int             i;
    char           *nm;

    if (node == NULL)
        return 1;
    if (node->nodetype == en_fcall) {
        if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon)
            return 0;
        nm = node->v.p[0]->v.sp;
        if (nm == NULL || (self != NULL && strcmp(nm, self) == 0))
            return 0;
        for (i = 0; i < ac_ninline; i++) {
            if (strcmp(nm, ac_inlines[i].name) == 0)
                return inline_fcall_ok(node->v.p[1], self);
        }
        return 0;
    }
    switch (node->nodetype) {
    case en_icon:
    case en_labcon:
    case en_autocon:
    case en_nacon:
    case en_fcon:
    case en_tempref:
        return 1;
    default:
        if (!inline_fcall_ok(node->v.p[0], self))
            return 0;
        return inline_fcall_ok(node->v.p[1], self);
    }
}

static int
inline_stmt_calls_ok(stmt, self)
    struct snode   *stmt;
    char           *self;
{
    while (stmt != NULL) {
        if (!inline_fcall_ok(stmt->exp, self))
            return 0;
        if (stmt->s1 != NULL && !inline_stmt_calls_ok(stmt->s1, self))
            return 0;
        if (stmt->s2 != NULL && stmt->stype != st_for
            && stmt->stype != st_case
            && !inline_stmt_calls_ok(stmt->s2, self))
            return 0;
        stmt = stmt->next;
    }
    return 1;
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

void
inline_offer(sp, stmt)
    SYM            *sp;
    struct snode   *stmt;
{
    /*
     * HEAD had no inliner.  Offer is off until x/step inlining in
     * bd_render is proven not to feed .ldivs a 0 divisor.
     */
    (void) sp;
    (void) stmt;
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

/* TODO
   If we're generating a prototype file, output this function's prototype here.
*/
        global_flag = 0;
        block(sp);
        funcbottom();
        global_flag = save_flag;
    }
    --in_function;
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

void
funcbottom()
{
    nl();
    check_table(lsyms.head);
    lc_auto = 0;
    if (Options.List)
        fprintf( list, "\n\n*** local symbol table ***\n\n" );
    list_table(&lsyms, 0);
    if (Options.List)
        fprintf( list, "\n\n\n" );
    release_local();    /* release local symbols */
}

void
block(sp)
    SYM            *sp;
{
    struct snode   *stmt;

    needpunc(begin);

    dodecl(sc_auto);
    lc2_auto = lc_base = lc_auto;

    stmt = compound(FALSE);

    stmt = joinsnode(autohead, stmt);

    autohead = autotail = NULL;

    if (lc2_auto > lc_auto)
        lc_auto = lc2_auto;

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
            inline_offer(sp, stmt);
        genfunc(stmt);
    }

    flush_peep();

    getsym();
}
