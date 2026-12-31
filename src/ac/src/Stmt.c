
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
 * $Log:	Stmt.c,v $
 * Revision 3.33  90/04/05  22:46:46  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:25:46  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Stmt.c
 * 
 * The statement module handles all of the possible c statements and builds a
 * parse tree of the statements.
 * 
 * Each routine returns a pointer to a statement parse node which reflects the
 * statement just parsed.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        <ctype.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

extern TABLE    tagtable;   /* Decl.c: tags are block-scoped */
extern int      tag_block;
extern SYM     *tag_mark;
extern char    *in_line;
extern TYP     *asforcefit();
extern struct enode *no_value();     /* Expr.c */
extern void     cplx_truth();
extern TYP      stdint;
extern TYP     *expression();

/* a controlling expression: a complex one tests z != 0 */
static TYP     *
cond_expr(node)
    struct enode  **node;
{
    TYP            *tp;

    tp = expression(node);
    if (IS_CPLX(tp)) {
        cplx_truth(node, tp);
        tp = &stdint;
    }
    return tp;
}
extern char     infile[];
extern int      in_line_used;

extern int      dbxlnum;
extern long     intexpr();
extern long     intexpr_ll();

/*
 * The switch being parsed has a long long value (sw_ll): its cases keep
 * the high halves for codegen (ll_switch_selector).  sw_hpos/sw_hneg:
 * the high half of every case whose low half is >= 0 / < 0.
 */
static int      sw_ll = 0;
static int      sw_hpos_set, sw_hneg_set;
static long     sw_hpos, sw_hneg;
extern SYM     *search();
extern TYP     *expression();
extern char    *itoa();
extern char    *litlate();
extern char    *xalloc();
extern struct enode *makenode();
extern void     dodecl();
extern int      blockdeclbegin();
extern int      castbegin();

int             dbxfile = FALSE;/* Is this the first # 1 "file" command */
int             dbxincl = 0;    /* Are we in an include file */

struct snode   *statement();    /* forward declaration */

void
addauto(snp)
    struct snode   *snp;
{
    if (snp == NULL)
        return;

    if (autohead == NULL)
        autohead = autotail = snp;
    else
        autotail->next = snp;

    if (autotail != NULL)
        while (autotail->next != NULL)
            autotail = autotail->next;
}

struct snode   *
makesnode(ty)
    enum e_stmt     ty;
{
    struct snode   *snp;

    snp = (struct snode *) xalloc(sizeof(struct snode));

    snp->stype = ty;

    snp->s1 = snp->s2 = snp->next = NULL;
    snp->label = NULL;
    snp->exp = NULL;
    snp->line = lineno;     /* -g: DEBUGLINE before its code */
    snp->file = curfile;

    return (snp);
}

struct snode   *
joinsnode(s1, s2)
    struct snode   *s1, *s2;
{
    struct snode   *head, *tail;

    head = s1;
    if (head == NULL)
        head = s2;
    else {
        tail = head;
        while (tail->next != NULL)
            tail = tail->next;
        tail->next = s2;
    }
    return (head);
}

struct dnode   *
makednode(tag)
    int             tag;
{
    struct dnode   *dp;

    dp = (struct dnode *) xalloc(sizeof(struct dnode));

    dp->tag = tag;
    dp->sp = NULL;
    dp->ref = NULL;
    dp->next = NULL;
    dp->nest = dp->label = 0;

    return (dp);
}

struct snode   *
whilestmt()

/*
 * whilestmt parses the c while statement.
 */
{
    struct snode   *snp;

    snp = makesnode(st_while);
    getsym();
    if (lastst != openpa)
        error(ERR_EXPREXPECT, NULL);
    else {
        getsym();
        if (cond_expr(&(snp->exp)) == NULL)
            error(ERR_EXPREXPECT, NULL);
        needpunc(closepa);
        snp->s1 = statement();
    }
    return snp;
}

struct snode   *
declarestmt(sp)
    SYM            *sp;

/*
 * Generate a source code declaration for DBX
 */

{
    return (NULL);
}

struct snode   *
entrystmt()

/*
 * Generate a source code block entry for DBX
 */

{
    return (NULL);
}

struct snode   *
exitstmt()

/*
 * Generate a source code block exit for DBX
 */

{
    return (NULL);
}

struct snode   *
includestmt()

/*
 * Generate a source code line reference for DBX
 */

{
    return (NULL);
}

struct snode   *
filestmt()

/*
 * Generate a source code include declaration for DBX
 */

{
    return (NULL);
}

struct snode   *
linestmt()

/*
 * Generate a source code line reference for DBX
 */

{
    return (NULL);
}

struct snode   *
commentstmt()

/*
 * Generate a source code comment
 */

{
    struct snode   *snp = NULL;
    char           *s;
    int             len;

    if (!in_line_used) {
        in_line_used = TRUE;
        snp = makesnode(st_comment);

        s = litlate(in_line);
        len = strlen(s) - 1;
        if (s[len] == '\n')
            s[len] = '\0';

        snp->exp = makenode(en_comment, s, NULL);
    }
    return snp;
}

struct snode   *
asmstmt()

/*
 * Generate an assembly source statement
 */

{
    struct snode   *snp = NULL;
    char           *s;

    snp = makesnode(st_asm);
    s = litlate(laststr);
    snp->exp = makenode(en_asm, s, NULL);

    getsym();

    return snp;
}

struct snode   *
dostmt()

/*
 * dostmt parses the c do-while construct.
 */
{
    struct snode   *snp;

    snp = makesnode(st_do);
    getsym();
    snp->s1 = statement();
    if (lastst != kw_while)
        error(ERR_WHILEXPECT, NULL);
    else {
        getsym();
        if (lastst != openpa)
            error(ERR_EXPREXPECT, NULL);
        else {
            getsym();
            if (cond_expr(&(snp->exp)) == NULL)
                error(ERR_EXPREXPECT, NULL);
            needpunc(closepa);
        }
        if (lastst != end)
            needpunc(semicolon);
    }
    return snp;
}

struct snode   *
forstmt()
{
    struct snode   *snp;
    struct snode   *inits;
    struct snode   *ahead;
    struct snode   *atail;
    TABLE           nsyms;
    SYM            *curr;
    SYM            *last;
    int             local_base;
    int             local_auto;
    int             used_decl;

    snp = makesnode(st_for);
    getsym();
    needpunc(openpa);

    /*
     * C99: for ( declaration ; cond ; incr ) stmt
     * Parse as { decl-inits; for (; cond; incr) stmt } with a nested
     * symbol scope so the declared names end with the for statement.
     */
    used_decl = 0;
    inits = NULL;
    ahead = NULL;
    atail = NULL;
    local_base = 0;
    local_auto = 0;
    nsyms.head = NULL;
    nsyms.tail = NULL;

    if (fordeclbegin()) {
        used_decl = 1;
        local_base = lc_base;
        local_auto = lc_auto;
        nsyms.head = lsyms.head;
        nsyms.tail = lsyms.tail;
        ahead = autohead;
        atail = autotail;
        autohead = autotail = NULL;
        nest_level++;

        dodecl(sc_auto);
        /* declare() already ate the ';' after the declarator list */
        inits = autohead;
        autohead = autotail = NULL;
        if (lc_auto > lc2_auto)
            lc2_auto = lc_auto;
        snp->label = NULL;
    }
    else {
        if (expression(&(snp->label)) == NULL)
            snp->label = NULL;
        else
            snp->label = no_value(snp->label);
        needpunc(semicolon);
    }

    snp->stype = st_for;
    if (cond_expr(&(snp->exp)) == NULL)
        snp->exp = NULL;
    needpunc(semicolon);
    if (expression(&(snp->s2)) == NULL)
        snp->s2 = NULL;
    else
        snp->s2 = no_value(snp->s2);
    needpunc(closepa);
    snp->s1 = statement();

    if (used_decl) {
        if (nsyms.head != NULL)
            last = nsyms.tail;
        else
            last = (SYM *) & lsyms.head;

        for (curr = last->next; curr != NULL; curr = curr->next) {
            if (curr->storage_class == sc_label
                || curr->storage_class == sc_ulabel)
                last = curr;
            else
                last->next = curr->next;
        }
        lsyms.tail = last;

        lc_auto = local_auto;
        lc_base = local_base;
        nest_level--;

        autohead = ahead;
        autotail = atail;

        if (inits != NULL)
            return joinsnode(inits, snp);
    }

    return snp;
}

struct snode   *
ifstmt()

/*
 * ifstmt parses the c if statement and an else clause if one is present.
 */
{
    struct snode   *snp;

    snp = makesnode(st_if);
    getsym();
    if (lastst != openpa)
        error(ERR_EXPREXPECT, NULL);
    else {
        getsym();
        if (cond_expr(&(snp->exp)) == NULL)
            error(ERR_EXPREXPECT, NULL);
        needpunc(closepa);
        snp->s1 = statement();
        if (lastst == kw_else) {
            getsym();
            snp->s2 = statement();
        }
        else
            snp->s2 = NULL;
    }
    return snp;
}

/*
 * Case labels inside another statement of the switch body (Duff's device,
 * "switch (n) do { case 0: ... } while (...)"): the label becomes an
 * ordinary one, and the switch gets a case that goes to it.  These cases
 * are collected here and put ahead of the others.
 */
static struct snode *sw_extra = NULL;
static int      sw_in = 0;              /* inside a switch */
static int      sw_direct = 0;          /* the next statement is a case's own */
static int      sw_far = 0;             /* 64-bit cases that are far apart */

/* the value after "case"; *hi gets the high half of a 64-bit one */
static long
case_value(hi)
    long           *hi;
{
    long            v;

    *hi = 0;
    if (!sw_ll)
        return intexpr();
    v = intexpr_ll(hi);
    if (v >= 0 ? (sw_hpos_set && *hi != sw_hpos)
        : (sw_hneg_set && *hi != sw_hneg))
        sw_far = 1;
    if (v >= 0) {
        sw_hpos = *hi;
        sw_hpos_set = 1;
    }
    else {
        sw_hneg = *hi;
        sw_hneg_set = 1;
    }
    return v;
}

/* a case (or default, if dflt) that goes to label lab */
static void
extra_case(v, hi, dflt, lab)
    long            v, hi;
    int             dflt;
    long            lab;
{
    struct snode   *cs, *go, *p;

    go = makesnode(st_goto);
    go->label = (long *) lab;
    cs = makesnode(st_case);
    cs->label = (long *) v;
    cs->value = hi;
    cs->s2 = dflt ? (struct snode *) 1 : NULL;
    cs->s1 = go;
    if (sw_extra == NULL)
        sw_extra = cs;
    else {
        for (p = sw_extra; p->next != NULL; p = p->next)
            ;
        p->next = cs;
    }
}

#define MAX_RANGE   1024

/*
 * The values of GNU C "case v ... last:" after the first, once the ...
 * has been read: cases that go to the label returned.
 */
static long
case_range(v, hi)
    long            v, hi;
{
    long            last, h, lab;
    int             n;

    getsym();
    last = case_value(&h);
    lab = nextlabel++;
    if (last < v || h != hi) {
        error(ERR_SYNTAX, "empty case range");
        return lab;
    }
    for (n = 0; v < last; n++) {
        if (n >= MAX_RANGE) {
            error(ERR_SYNTAX, "case range too large");
            break;
        }
        v++;
        extra_case(v, hi, 0, lab);
    }
    return lab;
}

/* case / default as a labelled statement below the switch's own level */
static struct snode *
nestedcase()
{
    struct snode   *snp;
    long            v, hi, lab;
    int             dflt;

    dflt = (lastst == kw_default);
    getsym();
    v = hi = 0;
    lab = nextlabel++;
    if (!dflt)
        v = case_value(&hi);
    extra_case(v, hi, dflt, lab);
    snp = makesnode(st_label);
    snp->label = (long *) lab;
    if (!dflt && lastst == ellipsis) {
        snp->next = makesnode(st_label);
        snp->next->label = (long *) case_range(v, hi);
    }
    needpunc(colon);
    return snp;
}

/*
 * A statement of a switch, or a declaration among them ("case 1:; int n
 * = f();"): its initializers, NULL if there are none.
 */
static struct snode *
switch_item()
{
    struct snode   *s;

    if (!blockdeclbegin()) {
        sw_direct = 1;
        return statement();
    }
    autohead = autotail = NULL;
    dodecl(sc_auto);
    if (lc_auto > lc2_auto)
        lc2_auto = lc_auto;
    s = autohead;
    autohead = autotail = NULL;
    return s;
}

/* forget the symbols a block added to lsyms after last; labels stay */
static void
end_scope(last)
    SYM            *last;
{
    SYM            *curr;

    if (last == NULL)
        last = (SYM *) & lsyms.head;
    for (curr = last->next; curr != NULL; curr = curr->next) {
        if (curr->storage_class == sc_label
            || curr->storage_class == sc_ulabel)
            last = curr;
        else
            last->next = curr->next;
    }
    lsyms.tail = last;
}

struct snode   *
casestmt()

/*
 * cases are returned as seperate statements. for normal cases label is the
 * case value and s2 is zero. for the default case s2 is nonzero.
 */
{
    struct snode   *snp;
    struct snode   *head, *tail;
    long            caselab, hi, rlab;

    rlab = 0;
    snp = makesnode(st_case);
    if (lastst == kw_case) {
        getsym();
        snp->s2 = (struct snode *) NULL;
        snp->stype = st_case;
        caselab = case_value(&hi);  /* This is rather strange code */
        snp->value = hi;
        if (lastst == ellipsis)
            rlab = case_range(caselab, hi);
        snp->label = (long *) caselab;  /* To recase the label, as
                         * ptr */
    }
    else if (lastst == kw_default) {
        getsym();
        snp->s2 = (struct snode *) 1;
    }
    else {
        error(ERR_NOCASE, NULL);
        return NULL;
    }
    needpunc(colon);
    head = NULL;
    if (rlab != 0) {
        head = tail = makesnode(st_label);
        head->label = (long *) rlab;
    }

    while (lastst != end && lastst != kw_case && lastst != kw_default) {
        struct snode   *s;

        s = switch_item();      /* NULL for an empty statement: case 1: ; */
        if (s == NULL)
            continue;
        if (head == NULL)
            head = tail = s;
        else
            tail->next = s;
        while (tail->next != NULL)
            tail = tail->next;
    }

    snp->s1 = head;
    return snp;
}

int
checkcases(head)

/*
 * checkcases will check to see if any duplicate cases exist in the case list
 * pointed to by head.
 */
    struct snode   *head;
{
    struct snode   *top, *cur;

    cur = top = head;
    while (top != NULL) {
        cur = top->next;
        while (cur != NULL) {
            /* s2 marks default; s1 is the body, which does not matter */
            if ((!cur->s2 && !top->s2 && cur->label == top->label
                 && (!sw_ll || cur->value == top->value))
                || (cur->s2 && top->s2)) {
#if AC_DEBUG
                fprintf(AC_DIAG_STREAM, " duplicate case label %d\n", cur->label);
#endif
                return TRUE;
            }
            cur = cur->next;
        }
        top = top->next;
    }
    return FALSE;
}

/*
 * A 64-bit switch whose cases do not share a high half: select on
 * (t = v, t == c1 ? 1 : t == c2 ? 2 : ... 0) and number the cases.
 */
static void
far_switch(node, tp, cases)
    struct enode  **node;
    TYP            *tp;
    struct snode   *cases;
{
    struct enode   *sel, *t, *c;
    struct snode   *cs;
    long            off, n;

    lc2_auto += 8;
    off = -(long) ((lc2_auto + 1) & ~1);
    lc2_auto = (int) -off;
    sel = makenode(en_icon, 0L, NULL);
    sel->constflag = 1;
    n = 0;
    for (cs = cases; cs != NULL; cs = cs->next) {
        if (cs->stype != st_case || cs->s2 != NULL)
            continue;
        n++;
        t = makenode(en_autocon, off, NULL);
        (void) deref(&t, tp);
        c = makenode(en_icon, (long) cs->label,
                     makenode(en_icon, (long) cs->value, NULL));
        c->size = 8;
        c->constflag = 1;
        c->v.p[1]->constflag = 1;
        t = makenode(en_eq, t, c);
        c = makenode(en_icon, n, NULL);
        c->constflag = 1;
        sel = makenode(en_cond, t, makenode(en_void, c, sel));
        cs->label = (long *) n;
    }
    t = makenode(en_autocon, off, NULL);
    (void) deref(&t, tp);
    t = makenode(en_assign, t, *node);
    *node = makenode(en_void, t, sel);
}

struct snode   *
switchstmt()
{
    struct snode   *snp;
    struct snode   *head, *tail, *pre, *pretail;
    TYP            *tp;
    int             o_ll, o_ps, o_ns, o_in, o_far;
    long            o_hp, o_hn;
    struct snode   *o_extra;
    SYM            *o_syms;

    snp = makesnode(st_switch);
    getsym();
    needpunc(openpa);
    if ((tp = expression(&(snp->exp))) == NULL)
        error(ERR_EXPREXPECT, NULL);
    needpunc(closepa);
    o_ll = sw_ll;
    o_ps = sw_hpos_set;
    o_ns = sw_hneg_set;
    o_hp = sw_hpos;
    o_hn = sw_hneg;
    sw_ll = tp != NULL
        && (tp->type == bt_longlong || tp->type == bt_ulonglong);
    sw_hpos_set = sw_hneg_set = 0;
    sw_hpos = sw_hneg = 0;
    o_in = sw_in;
    o_far = sw_far;
    o_extra = sw_extra;
    sw_in = 1;
    sw_far = 0;
    sw_extra = NULL;
    head = NULL;
    if (lastst != begin) {
        /* one statement with the cases inside it */
        head = statement();
        for (tail = sw_extra; tail != NULL && tail->next != NULL;
             tail = tail->next)
            ;
        if (tail != NULL)       /* reached only through its labels */
            tail->s1->next = head;
        head = sw_extra;
        goto done;
    }
    getsym();
    o_syms = lsyms.head != NULL ? lsyms.tail : NULL;
    /*
     * C89 compound-statement: declarations may appear before the first
     * case/default (BearSSL ec_prime_i15 run_code, x509 T0 engines).
     */
    while (blockdeclbegin()) {
        dodecl(sc_auto);
        if (lc_auto > lc2_auto)
            lc2_auto = lc_auto;
        autohead = autotail = NULL;
    }
    /*
     * Statements before the first case/default (C allows them; they are
     * reached only through their own labels): switch (x) { L: ...; case 1:
     */
    pre = pretail = NULL;
    while (lastst != end && lastst != eof
           && lastst != kw_case && lastst != kw_default) {
        struct snode   *s;

        if ((s = switch_item()) == NULL)
            continue;
        if (pre == NULL)
            pre = pretail = s;
        else
            pretail->next = s;
        while (pretail->next != NULL)
            pretail = pretail->next;
    }
    while (lastst != end && lastst != eof) {
        struct snode   *cs;

        cs = casestmt();
        if (cs == NULL) {
            getsym();           /* not a case: already reported */
            continue;
        }
        if (head == NULL)
            head = tail = cs;
        else
            tail->next = cs;
        while (tail->next != NULL)
            tail = tail->next;
    }
    end_scope(o_syms);
    getsym();
    if (pre != NULL) {
        struct snode   *go, *lb;

        if (head != NULL) {
            /* first case: goto Lskip; pre...; Lskip: its own body */
            go = makesnode(st_goto);
            lb = makesnode(st_label);
            go->label = lb->label = (long *) (long) nextlabel++;
            go->next = pre;
            pretail->next = lb;
            lb->next = head->s1;
            head->s1 = go;
        } else if (sw_extra != NULL) {
            /* only nested cases: after the last one's goto, as above */
            for (tail = sw_extra; tail->next != NULL; tail = tail->next)
                ;
            tail->s1->next = pre;
        } else {
            /* no case at all: a default that skips them */
            head = makesnode(st_case);
            head->s2 = (struct snode *) 1;
            go = makesnode(st_goto);
            lb = makesnode(st_label);
            go->label = lb->label = (long *) (long) nextlabel++;
            go->next = pre;
            pretail->next = lb;
            head->s1 = go;
        }
    }
    if (sw_extra != NULL) {
        for (tail = sw_extra; tail->next != NULL; tail = tail->next)
            ;
        tail->next = head;
        head = sw_extra;
    }
done:
    if (checkcases(head))
        error(ERR_DUPCASE, NULL);
    if (sw_far) {
        far_switch(&(snp->exp), tp, head);
        sw_ll = 0;
    }
    snp->s1 = head;
    sw_in = o_in;
    sw_far = o_far;
    sw_extra = o_extra;
    /*
     * long long switch (codegen tells by is_ll_expr): value is the high
     * half of the cases with a low half >= 0, label that of the others.
     */
    snp->value = sw_ll ? sw_hpos : 0;
    snp->label = sw_ll ? (long *) sw_hneg : NULL;
    sw_ll = o_ll;
    sw_hpos_set = o_ps;
    sw_hneg_set = o_ns;
    sw_hpos = o_hp;
    sw_hneg = o_hn;
    return snp;
}

extern void     widen_ll();

int             func_ret_value = 0;   /* this function returns a value */

struct snode   *
retstmt()
{
    TYP            *tp;
    enum e_bt       ftype = lastfunc->tp->btp->type;
    struct snode   *snp;

    snp = makesnode(st_return);
    getsym();
    tp = expression(&(snp->exp));
    if (tp != NULL)
        func_ret_value = 1;     /* D0/D1 live at rts (PeepGen) */

    /* to or from C99 _Complex: converted as by assignment */
    if (tp != NULL && (IS_CPLX(tp) || IS_CPLX(lastfunc->tp->btp))
        && !(IS_CPLX(tp) && IS_CPLX(lastfunc->tp->btp)
             && tp->cplx == lastfunc->tp->btp->cplx)) {
        asforcefit(NULL, lastfunc->tp->btp, &(snp->exp), tp);
        tp = NULL;
    }

    /* 64-bit / unsigned long <-> floating point: Force.c helper calls */
    if (tp != NULL && tp->type != ftype
        && (((tp->type == bt_float || tp->type == bt_double)
             && (ftype == bt_longlong || ftype == bt_ulonglong
                 || ftype == bt_unsigned || ftype == bt_ulong))
            || ((ftype == bt_float || ftype == bt_double)
                && (tp->type == bt_longlong || tp->type == bt_ulonglong
                    || tp->type == bt_unsigned || tp->type == bt_ulong)))) {
        asforcefit(NULL, lastfunc->tp->btp, &(snp->exp), tp);
        tp = NULL;
    }

    /*
     * To _Bool, char or short: the caller uses all of D0, so the value is
     * converted here ("unsigned short f(x) { return x << 8; }" gave back
     * the int).  A value that already fits costs nothing (cast_narrow).
     * float and double to _Bool are compared with 0, not truncated first.
     */
    if (tp != NULL && tp->type != ftype
        && (ftype == bt_bool
            || (tp->type != bt_float && tp->type != bt_double
                && (ftype == bt_char || ftype == bt_uchar
                    || ftype == bt_short || ftype == bt_ushort)))) {
        asforcefit(NULL, lastfunc->tp->btp, &(snp->exp), tp);
        tp = NULL;
    }

    if (tp != NULL) {
        switch (tp->type) {
        case bt_float:
            if (ftype == bt_double) 
                snp->exp = makenode( en_cfd, snp->exp, NULL );
            else if (ftype != bt_float) 
                snp->exp = makenode( en_cfl, snp->exp, NULL );
            break;
        
        case bt_double:
            if (ftype == bt_float)
                snp->exp = makenode( en_cdf, snp->exp, NULL );
            else if (ftype != bt_double) 
                snp->exp = makenode( en_cdl, snp->exp, NULL );
            break;

        case bt_longlong:
        case bt_ulonglong:
            /* 64-bit value from a 32-bit function: keep the low longword. */
            if (ftype != bt_longlong && ftype != bt_ulonglong
                && ftype != bt_float && ftype != bt_double
                && ftype != bt_void && ftype != bt_struct
                && ftype != bt_union)
                snp->exp = makenode( en_llcl, snp->exp, NULL );
            break;

        default:
            if (ftype == bt_double)
                snp->exp = makenode( en_cld, snp->exp, NULL );
            else if (ftype == bt_float) 
                snp->exp = makenode( en_clf, snp->exp, NULL );
            else if (ftype == bt_longlong || ftype == bt_ulonglong)
                widen_ll(&(snp->exp), tp);
            break;
        }
    }

    if (lastst != end)
        needpunc(semicolon);
    return snp;
}

struct snode   *
breakstmt()
{
    struct snode   *snp;

    snp = makesnode(st_break);
    getsym();
    if (lastst != end)
        needpunc(semicolon);
    return snp;
}

struct snode   *
contstmt()
{
    struct snode   *snp;

    snp = makesnode(st_continue);
    getsym();
    if (lastst != end)
        needpunc(semicolon);
    return snp;
}

struct snode   *
exprstmt()

/*
 * exprstmt is called whenever a statement does not begin with a keyword. the
 * statement should be an expression.
 */
{
    struct snode   *snp;

    snp = makesnode(st_expr);
    if (expression(&(snp->exp)) == NULL) {
        error(ERR_EXPREXPECT, NULL);
        getsym();
    }
    else
        snp->exp = no_value(snp->exp);
    if (lastst != end)
        needpunc(semicolon);
    return snp;
}

struct snode   *
compound(look_ahead)
    int look_ahead;

/*
 * compound processes a block of statements and forms a linked list of the
 * statements within the block.
 * 
 * compound expects the input pointer to already be past the begin symbol of the
 * block.
 */
{
    struct snode   *head, *tail;
    struct snode   *ahead, *atail;
    TABLE           nsyms;
    int             local_base, local_auto, local_agg;
    int             otag_block;
    SYM            *otag_mark;

    local_base = lc_base;
    local_auto = lc_auto;
    local_agg = lc_agg;

    nsyms.head = lsyms.head;
    nsyms.tail = lsyms.tail;

    /* tags declared in the block are local to it (Decl.c) */
    otag_block = tag_block;
    otag_mark = tag_mark;
    tag_block = 1;
    tag_mark = tagtable.tail;

    ahead = autohead;
    atail = autotail;

    /*
     * C99: declarations may appear after statements.  Splice each
     * dodecl's auto-init stmts into the block list in source order
     * (do not prepend all inits at the end -- that reorders mid-block
     * decls ahead of earlier statements).
     */
    autohead = autotail = NULL;
    dodecl(sc_auto);

    nest_level++;

    if (lc_auto > lc2_auto)
        lc2_auto = lc_auto;

    head = tail = NULL;
    if (autohead != NULL) {
        head = tail = autohead;
        while (tail != NULL && tail->next != NULL)
            tail = tail->next;
        autohead = autotail = NULL;
    }

    while (lastst != end && lastst != eof) {
        if (blockdeclbegin()) {
            dodecl(sc_auto);
            if (autohead != NULL) {
                if (head == NULL)
                    head = autohead;
                else
                    tail->next = autohead;
                tail = autohead;
                while (tail != NULL && tail->next != NULL)
                    tail = tail->next;
                autohead = autotail = NULL;
            }
            if (lc_auto > lc2_auto)
                lc2_auto = lc_auto;
        }
        else {
            if (head == NULL)
                head = tail = statement();
            else
                tail->next = statement();
            while (tail != NULL && tail->next != NULL)
                tail = tail->next;
        }
    }

    if (lastst == eof)
        error( ERR_SYNTAX, "Unexpected end of file");

    if (look_ahead)
        getsym();

    autohead = ahead;
    autotail = atail;

    /* Remove all of the local symbols from the nested block */
    end_scope(nsyms.head != NULL ? nsyms.tail : NULL);

    /*
     * The block's structs, unions and arrays end with it: the next
     * block reuses their space (lc_agg_max keeps the deepest use).
     */
    lc_agg = local_agg;
    lc_auto = local_auto;
    lc_base = local_base;

    if (tag_mark != NULL) {
        tag_mark->next = NULL;
        tagtable.tail = tag_mark;
    }
    else
        tagtable.head = tagtable.tail = NULL;
    tag_block = otag_block;
    tag_mark = otag_mark;

    nest_level--;

    return head;
}

struct snode   *
labelstmt()

/*
 * labelstmt processes a label that appears before a statement as a seperate
 * statement.
 */
{
    struct snode   *snp;
    SYM            *sp;

    snp = makesnode(st_label);
    if ((sp = search(lastid, labsyms.head)) == NULL) {
        sp = (SYM *) xalloc(SZ_SYM);
        sp->name = litlate(lastid);
        sp->storage_class = sc_label;
        sp->tp = NULL;
        sp->value.i = nextlabel++;
        insert(sp, &labsyms);
    }
    else {
        if (sp->storage_class != sc_ulabel)
            error(ERR_LABEL, NULL);
        else
            sp->storage_class = sc_label;
    }
    getsym();       /* get past id */
    needpunc(colon);
    if (sp->storage_class == sc_label) {
        snp->label = (long *) sp->value.i;
        snp->next = NULL;
        return snp;
    }
    return NULL;
}

struct snode   *
gotostmt()

/*
 * gotostmt processes the goto statement and puts undefined labels into the
 * symbol table.
 */
{
    struct snode   *snp;
    SYM            *sp;

    getsym();
    if (lastst != id) {
        error(ERR_IDEXPECT, NULL);
        return NULL;
    }
    snp = makesnode(st_goto);
    if ((sp = search(lastid, labsyms.head)) == NULL) {
        sp = (SYM *) xalloc(SZ_SYM);
        sp->name = litlate(lastid);
        sp->value.i = nextlabel++;
        sp->storage_class = sc_ulabel;
        sp->tp = NULL;
        insert(sp, &labsyms);
    }
    getsym();       /* get past label name */
    if (lastst != end)
        needpunc(semicolon);
    if (sp->storage_class != sc_label && sp->storage_class != sc_ulabel)
        error(ERR_LABEL, NULL);
    else {
        snp->stype = st_goto;
        snp->label = (long *) (sp->value.i);
        snp->next = NULL;
        return snp;
    }
    return NULL;
}

struct snode   *
statement2()

/*
 * statement figures out which of the statement processors should be called
 * and transfers control to the proper routine.
 */
{
    struct snode   *snp, *snc, *ptr;

    snc = NULL;

    if (Options.Annote)
        snc = commentstmt();

    switch (lastst) {
    case semicolon:
        getsym();
        snp = NULL;
        break;
    case begin:
        getsym();
        snp = compound(TRUE);
        if (snc != NULL) {
            ptr = snc;
            while (ptr != NULL && ptr->next != NULL)
                ptr = ptr->next;
            ptr->next = snp;
            return snc;
        }
        return snp;
    case asmconst:
        snp = asmstmt();
        break;
    case kw_static_assert:
        do_static_assert();
        snp = NULL;
        break;
    case kw_if:
        snp = ifstmt();
        break;
    case kw_while:
        snp = whilestmt();
        break;
    case kw_for:
        snp = forstmt();
        break;
    case kw_return:
        snp = retstmt();
        break;
    case kw_break:
        snp = breakstmt();
        break;
    case kw_goto:
        snp = gotostmt();
        break;
    case kw_continue:
        snp = contstmt();
        break;
    case kw_do:
        snp = dostmt();
        break;
    case kw_switch:
        snp = switchstmt();
        break;
    case kw_case:
    case kw_default:
        if (sw_in) {
            snp = nestedcase();
            break;
        }
        error(ERR_NOCASE, NULL);
        getsym();
        snp = NULL;
        break;
    case id:
        while (isspace(lastch))
            getch();
        if (lastch == ':') {
            snp = labelstmt();
            if (snc != NULL) {
                ptr = snc;
                while (ptr != NULL && ptr->next != NULL)
                    ptr = ptr->next;
                ptr->next = snp;
                return snc;
            }
            return snp;
        }
        /* else fall through to process expression */
    default:
        if (lastst != eof)
            snp = exprstmt();
        break;
    }
    if (snc != NULL) {
        ptr = snc;
        while (ptr != NULL && ptr->next != NULL)
            ptr = ptr->next;
        ptr->next = snp;
        return snc;
    }
    return snp;
}

struct snode   *
statement()

/*
 * Get the next statement and if it is only a comment or debug or label then
 * get the next statement to it.
 */
{
    struct snode   *snp, *snc, *ptr;
    int             valid, has_label, is_block, direct;

    direct = sw_direct;
    sw_direct = 0;
    if (lastst == eof)
        return (NULL);

    /* `{ L: ; }` is complete; only a bare label takes the next statement. */
    is_block = (lastst == begin);

    if ((snp = statement2()) == NULL)
        return (NULL);

    valid = FALSE;
    has_label = FALSE;

    for (ptr = snp; ptr != NULL; ptr = ptr->next) {
        switch (ptr->stype) {
        case st_label:
            has_label = TRUE;
            break;
        case st_comment:
        case st_stabn:
        case st_stabs:
            break;
        default:
            valid = TRUE;
        }
    }

    /* "L: case 1:" and, as in C23, "L: }" */
    if (!valid && has_label && !is_block && lastst != end
        && !(direct && (lastst == kw_case || lastst == kw_default))) {
        sw_direct = direct;
        snc = statement();
        snp = joinsnode(snp, snc);
    }

    return (snp);
}
