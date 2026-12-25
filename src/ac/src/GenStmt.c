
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
 * $Log:	GenStmt.c,v $
 * Revision 3.33  90/04/05  23:07:37  lionel
 * Changed parameter convention to call_library to avoid name collisions.
 * Added optional entry and exit routines that receive function name and stack usage as parameters.
 * 
 * Revision 3.32  90/02/03  16:24:20  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * GenStmt.c Generates the assembly code.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"
#include    "stab.h"

int             breaklab;
int             contlab;
int             retlab;
int             fnamelab;

extern TYP      stdfunc;
extern struct amode push[], pop[];
extern struct enode *makenode();
extern struct amode *make_label();
extern struct amode *make_offset();
extern struct amode *make_immed();
extern struct amode *gen_expr();
extern struct ocode *peep_head;
extern struct ocode *peep_tail;
extern struct amode *ll_to_mem();
extern struct amode *copy_addr();
static int      stmt_has_label();
extern struct amode *make_delta();
extern struct snode *makesnode();
extern SYM     *gsearch();
extern char    *itoa(), *litlate();
extern char    *xalloc();

void   genstmt();

struct amode   *
makedreg(r)

/*
 * make an address reference to a data register.
 */
    enum e_am       r;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_dreg;
    ap->preg = r;
    return ap;
}

struct amode   *
makeareg(r)

/*
 * make an address reference to an address register.
 */
    enum e_am       r;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_areg;
    ap->preg = r;
    return ap;
}

struct amode   *
make_mask(mask)

/*
 * generate the mask address structure.
 */
    int             mask;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_mask;
    ap->offset = (struct enode *) mask;
    return ap;
}

struct amode   *
make_direct(i)

/*
 * make a direct reference to an immediate value.
 */
    char           *i;
{
    return make_offset(makenode(en_icon, i, NULL));
}

/*
 * -data=near: a __saveds function loads A4 with _LinkerDB on entry (A4
 * is in its movem save mask, so the epilogue restores the caller's).
 */
int
fn_saveds_near()
{
    if (!OPT_REF(OPT_OFF_DataNear) || lastfunc == NULL || lastfunc->tp == NULL)
        return 0;
    if (lastfunc->tp->qualifiers & QUAL_SAVEDS)
        return 1;
    /* struct X * __saveds f(): the keyword lands on the return type */
    return lastfunc->tp->btp != NULL
        && (lastfunc->tp->btp->qualifiers & QUAL_SAVEDS) != 0;
}

void
gen_load_a4()
{
    SYM            *sp;
    struct amode   *ap;

    sp = gsearch("_LinkerDB");
    if (sp == NULL) {   /* XREF _LinkerDB, as for the helper calls */
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = &stdfunc;
        sp->name = "_LinkerDB";
        sp->storage_class = sc_external;
        sp->storage_type = sc_library;
        sp->value.i = 1;
        insert(sp, &gsyms);
        --global_flag;
    }
    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = makenode(en_intrlab, "_LinkerDB", NULL);
    gen_code(op_lea, 4, ap, makeareg((enum e_am) 4));
}

struct amode   *
make_intrlab(s)

/*
 * generate a direct reference to an intrinsic label.
 */
    char           *s;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = makenode(en_intrlab, s, NULL);
    return ap;
}

struct amode   *
make_strlab(s)

/*
 * generate a direct reference to a string label.
 */
    char           *s;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = makenode(en_nacon, s, NULL);
    return ap;
}

int
numlines(stmt)          /* Return 0, 1, 2, or 3 for number */

/*
 *  Return the number of non-comment statements with a max of 3
 */
    struct snode   *stmt;
{
    int             count = 0;

    while (stmt != NULL) {
        if (stmt->stype != st_comment) {
            count++;
            if (count > 2)
                return (count);
        }
        stmt = stmt->next;
    }
    return (count);
}

void
gencomment(stmt)

/*
 * Generate a comment line
 */
    struct snode   *stmt;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = stmt->exp;
    gen_code(op_comment, 0, ap, NULL);
}

/* -g: mark the code that follows as stmt's source line (OutCode) */
static void
gendline(stmt)
    struct snode   *stmt;
{
    struct amode   *ap, *ap2;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = makenode(en_icon, (long) stmt->line, NULL);
    ap2 = NULL;
    if (stmt->file != NULL) {
        ap2 = (struct amode *) xalloc(sizeof(struct amode));
        ap2->mode = am_direct;
        ap2->offset = makenode(en_comment, stmt->file, NULL);
    }
    gen_code(op_dline, 0, ap, ap2);
}

void
genasm(stmt)

/*
 * Generate a assembly line
 */
    struct snode   *stmt;
{
    struct amode   *ap;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_direct;
    ap->offset = stmt->exp;
    gen_code(op_asm, 0, ap, NULL);
}

void
genstabn(stmt)

/*
 * Generate a stabn statement
 */
    struct snode   *stmt;
{
#ifdef GENERATE_DBX
    struct amode   *ap;
    struct dnode   *dp;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    dp = stmt->exp->v.dp;
    ap->mode = am_direct;
    ap->offset = makenode(en_stabn, (struct enode *) dp, NULL);
    gen_code(op_stabn, 0, ap, NULL);
#endif
}

void
genstabs(stmt)

/*
 * Generate a stabs statement
 */
    struct snode   *stmt;
{
#ifdef GENERATE_DBX
    struct amode   *ap;
    struct dnode   *dp;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    dp = stmt->exp->v.dp;
    ap->mode = am_direct;
    ap->offset = makenode(en_stabs, (struct enode *) dp, NULL);
    gen_code(op_stabs, 0, ap, NULL);
#endif
}

void
genwhile(stmt)

/*
 * generate code to evaluate a while statement.
 */
    struct snode   *stmt;
{
    int             lab1, lab2;
    int             determine, cond;

    initstack();        /* initialize temp registers */
    lab1 = contlab;     /* save old continue label */
    lab2 = breaklab;    /* save old break label */
    contlab = nextlabel++;  /* new continue label */


    determine = cond = FALSE;

    if (Options.Optimize) { /* Check for constant condition */
        opt4(&stmt->exp);
        if (stmt->exp != NULL && stmt->exp->nodetype == en_icon) {
            determine = 1;
            cond = (stmt->exp->v.i != 0);
        }
    }

    if (determine && !cond && stmt_has_label(stmt->s1))
        determine = 0;      /* a goto may enter the loop */

    if (determine && !cond) /* Condition is always false */
        return;

    if (Options.Optimize && numlines(stmt->s1) > 0 && !determine) {
        /* test at the bottom, as gen_for */
        int             body;

        body = nextlabel++;
        breaklab = nextlabel++;
        initstack();
        gen_code(op_bra, 0, make_label(contlab), NULL);
        gen_label(body);
        genstmt(stmt->s1);
        initstack();
        gen_label(contlab);
        truejp(stmt->exp, body);
        gen_label(breaklab);
        breaklab = lab2;
        contlab = lab1;
        return;
    }

    gen_label(contlab);

    if (numlines(stmt->s1) > 0) {   /* has block */
        breaklab = nextlabel++;
        initstack();
        if (!determine || !cond)
            falsejp(stmt->exp, breaklab);
        genstmt(stmt->s1);
        gen_code(op_bra, 0, make_label(contlab), NULL);
        gen_label(breaklab);
        breaklab = lab2;/* restore old break label */
    }
    else {          /* no loop code */
        initstack();
        if (!determine || !cond)
            truejp(stmt->exp, contlab);
    }
    contlab = lab1;     /* restore old continue label */
}

void
gen_for(stmt)

/*
 * generate code to evaluate a for loop
 */
    struct snode   *stmt;
{
    int             old_break, old_cont, exit_label, loop_label, size;
    int             test_label;

    old_break = breaklab;
    old_cont = contlab;
    loop_label = nextlabel++;
    exit_label = nextlabel++;
    contlab = nextlabel++;
    initstack();
    if (stmt->label != NULL) {
        size = natural_size(stmt->label);
        gen_expr(stmt->label, F_ALL | F_NOVALUE | F_FREG, size );
    }
    /*
     * Optimizing: test at the bottom.  The loop is entered by a branch
     * to the test, so each iteration takes one conditional branch
     * instead of a test at the top and a bra back (same size).
     */
    if (Options.Optimize && stmt->exp != NULL
        && stmt->exp->nodetype != en_icon) {
        test_label = nextlabel++;
        initstack();
        gen_code(op_bra, 0, make_label(test_label), NULL);
        gen_label(loop_label);
        if (numlines(stmt->s1) > 0) {
            breaklab = exit_label;
            genstmt(stmt->s1);
        }
        initstack();
        gen_label(contlab);
        if (stmt->s2 != NULL) {
            size = natural_size( stmt->s2 );
            gen_expr(stmt->s2, F_ALL | F_NOVALUE | F_FREG, size );
        }
        initstack();
        gen_label(test_label);
        truejp(stmt->exp, loop_label);
        breaklab = old_break;
        contlab = old_cont;
        gen_label(exit_label);
        return;
    }
    gen_label(loop_label);
    initstack();
    if (stmt->exp != NULL)
        falsejp(stmt->exp, exit_label);
    if (numlines(stmt->s1) > 0) {
        breaklab = exit_label;
        genstmt(stmt->s1);
    }
    initstack();
    gen_label(contlab);
    if (stmt->s2 != NULL) {
        size = natural_size( stmt->s2 );
        gen_expr(stmt->s2, F_ALL | F_NOVALUE | F_FREG, size );
    }
    gen_code(op_bra, 0, make_label(loop_label), NULL);
    breaklab = old_break;
    contlab = old_cont;
    gen_label(exit_label);
}

void
genif(stmt)

/*
 * generate code to evaluate an if statement.
 */
    struct snode   *stmt;
{
    int             lab1, lab2;
    int             determine, cond;

    lab1 = nextlabel++; /* else label */
    lab2 = nextlabel++; /* exit label */

    determine = cond = FALSE;

    if (Options.Optimize) { /* Check for constant conditions */
        opt4(&stmt->exp);
        if (stmt->exp != NULL && (stmt->exp->nodetype == en_icon)) {
            cond = (stmt->exp->v.i != 0);
            /* the arm not taken goes, unless a goto may enter it */
            determine = !stmt_has_label(cond ? stmt->s2 : stmt->s1);
        }
    }

    initstack();        /* clear temps */

    if (!determine)
        falsejp(stmt->exp, lab1);

    if (!determine || cond)
        genstmt(stmt->s1);

    if (numlines(stmt->s2) > 0) {   /* else part exists */
        if (!determine) {
            gen_code(op_bra, 0, make_label(lab2), NULL);
            gen_label(lab1);
        }
        if (!determine || !cond)
            genstmt(stmt->s2);
        if (!determine)
            gen_label(lab2);
    }
    else {          /* no else code */
        if (!determine)
            gen_label(lab1);
    }
}

void
gendo(stmt)

/*
 * generate code for a do - while loop.  continue goes to the test, not to
 * the top of the body.
 */
    struct snode   *stmt;
{
    int             oldcont, oldbreak;
    int             toplab;
    int             determine, cond;

    oldcont = contlab;
    oldbreak = breaklab;
    toplab = nextlabel++;
    contlab = nextlabel++;
    breaklab = nextlabel++;
    gen_label(toplab);

    determine = cond = FALSE;

    if (Options.Optimize) {
        opt4(&stmt->exp);
        if (stmt->exp != NULL && stmt->exp->nodetype == en_icon) {
            determine = 1;
            cond = (stmt->exp->v.i != 0);
        }
    }

    genstmt(stmt->s1);          /* generate body */
    gen_label(contlab);
    initstack();
    if (!determine)
        truejp(stmt->exp, toplab);
    else if (cond)
        gen_code(op_bra, 0, make_label(toplab), NULL);
    gen_label(breaklab);
    breaklab = oldbreak;
    contlab = oldcont;
}

void
call_library(lib_name)

/*
 * generate a call to a library routine.
 */
    char           *lib_name;
{
    SYM            *sp;

    sp = gsearch(lib_name);
    if (sp == NULL) {
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = &stdfunc;
        sp->name = lib_name;
        sp->storage_class = sc_external;
        sp->storage_type = sc_library;
        sp->value.i = 1;		/* Make it referenced   */
        insert(sp, &gsyms);
        --global_flag;
    }
    gen_code(op_jsr, 0, make_intrlab(lib_name), NULL);
}

/* a case value less its predecessor, as the 32-bit sub.l computes it */
static long
case_delta(v, prev)
    long            v, prev;
{
    unsigned long   u;

    u = ((unsigned long) v - (unsigned long) prev) & 0xFFFFFFFFUL;
    return (u & 0x80000000UL) ? -(long) (~u & 0xFFFFFFFFUL) - 1L : (long) u;
}

#define CHAIN_MAX 64

/*
 * Small sparse switch inline, like SAS/C: the cases sorted and the
 * value in D0 brought down to each in turn,
 *     tst.l D0 / beq L0 / subq.l #2,D0 / beq L2 / sub.l #98,D0 / beq L100
 *     bra Ldefault
 * instead of jsr .cswitch and its 8-byte entries (also a linear search).
 * Used when no larger; labels as genswitch() gives them.
 */
static int
gen_case_chain(stmt)
    struct snode   *stmt;
{
    long            val[CHAIN_MAX];
    int             lab[CHAIN_MAX];
    struct snode   *st, *defcase;
    int             n, i, j, curlab, deflab;
    long            prev, d, chain, table, tv;
    int             tl;

    n = 0;
    for (st = stmt; numlines(st) > 0; st = st->next)
        if (st->s2 == NULL && ++n > CHAIN_MAX)
            return 0;
    /* the sizes, before any label is given out */
    chain = 4;          /* bra Ldefault */
    prev = 0;
    for (i = 0, st = stmt; numlines(st) > 0; st = st->next) {
        if (st->s2 != NULL)
            continue;
        val[i++] = (long) (int) st->label;
    }
    for (i = 1; i < n; i++)     /* insertion sort */
        for (j = i; j > 0 && val[j - 1] > val[j]; j--) {
            tv = val[j];
            val[j] = val[j - 1];
            val[j - 1] = tv;
        }
    for (i = 0; i < n; i++) {
        d = case_delta(val[i], prev);
        chain += (d >= -8 && d <= 8) ? 2 + 4 : 6 + 4;
        prev = val[i];
    }
    table = 6 + 8L * n + 8;
    if (chain > table)
        return 0;

    /* labels: consecutive empty cases share one (as genswitch) */
    curlab = nextlabel++;
    defcase = NULL;
    n = 0;
    for (st = stmt; numlines(st) > 0; st = st->next) {
        if (st->s2 != NULL) {
            st->label = (long *) curlab;
            defcase = st;
        }
        else {
            val[n] = (long) (int) st->label;
            lab[n++] = curlab;
            st->label = (long *) curlab;
        }
        if (numlines(st->s1) > 0 && numlines(st->next) > 0)
            curlab = nextlabel++;
    }
    deflab = defcase != NULL ? (int) (long) defcase->label : breaklab;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && val[j - 1] > val[j]; j--) {
            tv = val[j];
            val[j] = val[j - 1];
            val[j - 1] = tv;
            tl = lab[j];
            lab[j] = lab[j - 1];
            lab[j - 1] = tl;
        }
    prev = 0;
    for (i = 0; i < n; i++) {
        d = case_delta(val[i], prev);
        if (d == 0)
            gen_code(op_tst, 4, makedreg(am_dreg), NULL);
        else if (d > 0 && d <= 8)
            gen_code(op_subq, 4, make_immed(d), makedreg(am_dreg));
        else if (d < 0 && d >= -8)
            gen_code(op_addq, 4, make_immed(-d), makedreg(am_dreg));
        else
            gen_code(op_sub, 4, make_immed(d), makedreg(am_dreg));
        gen_code(op_beq, 0, make_label(lab[i]), NULL);
        prev = val[i];
    }
    gen_code(op_bra, 0, make_label(deflab), NULL);
    return 1;
}

void
genswitch(stmt)

/*
 * generate a linear search switch statement.
 */
    struct snode   *stmt;
{
    int             curlab;
    struct snode   *defcase;
    struct amode   *ap;

    curlab = nextlabel++;
    defcase = NULL;
    initstack();
    ap = gen_expr(stmt->exp, F_DREG | F_VOL, 4);
    if (ap->preg != am_none)
        gen_code(op_move, 4, ap, makedreg(am_dreg));
    stmt = stmt->s1;

    if (gen_case_chain(stmt))
        return;

    call_library(".cswitch");

    while (numlines(stmt) > 0) {
        if (stmt->s2 != NULL) { /* default case ? */
            stmt->label = (long *) curlab;
            defcase = stmt;
        }
        else {
            gen_code(op_dc, 4, make_label(curlab),
                 make_direct(stmt->label));
            stmt->label = (long *) curlab;
        }
        if (numlines(stmt->s1) > 0 && numlines(stmt->next) > 0)
            curlab = nextlabel++;
        stmt = stmt->next;
    }

    if (defcase == NULL)
        gen_code(op_dc, 4, make_direct(NULL), make_label(breaklab));
    else
        gen_code(op_dc, 4, make_direct(NULL), make_label((int) (defcase->label)));
}

int
bswitch(list)

/*
 * bswitch implements a bubble sort on the statement list.
 */
    struct snode  **list;
{
    int             rc;
    struct snode   *sp1, *sp2;

    if (list == NULL)
        return 0;
    sp1 = *list;
    if (sp1 == NULL || sp1->next == NULL)
        return 0;
    rc = bswitch(&(sp1->next));
    sp2 = sp1->next;
    if (sp1->value > sp2->value || sp2->s2 != NULL) {
        sp1->next = sp2->next;
        sp2->next = sp1;
        *list = sp2;
        return 1;
    }
    return rc;
}

void
gendirswitch(stmt, minval, maxval)

/*
 * generate a direct table lookup switch statement.
 */
    struct snode   *stmt;
    int             minval, maxval;
{
    int             curlab, num, tablab;
    struct snode   *defcase, *st2, *st3;
    struct amode   *ap, *ap1, *ap2, *ap3;

    defcase = NULL;
    tablab = nextlabel++;
    curlab = nextlabel++;
    initstack();

    st3 = NULL;
    for (st2 = stmt->s1; numlines(st2) > 0; st2 = st2->next) {
        if (st2->stype == st_case) {
            st3 = st2;  /* Save the last case    */
            if (st2->s2 != NULL) {  /* Default case                 */
                st2->label = (long *) curlab;
                defcase = st2;
            }
            else {
                st2->value = (int) st2->label;
                st2->label = (long *) curlab;
            }
            if (numlines(st2->s1) > 0 && numlines(st2->next) > 0)
                curlab = nextlabel++;
        }
    }

    ap = gen_expr(stmt->exp, F_DREG, 4);

    if (ap == NULL)
        return;

    make_legal(ap, F_DREG, 4);
    ap1 = makedreg(am_dreg);

    if ((int) ap->preg != 0)
        gen_code(op_move, 4, ap, ap1);

    /*
     * One unsigned bounds test: x - min > max - min also catches x < min.
     */
    if (minval != 0)
        gen_code(op_sub, 4, make_immed(minval), ap1);
    gen_code(op_cmp, 4, ap1, make_immed(maxval - minval));
    if (defcase == NULL)
        gen_code(op_bhi, 0, make_label(breaklab), NULL);
    else
        gen_code(op_bhi, 0, make_label((int) defcase->label), NULL);

    /*
     * PC-relative word table (no relocations):
     *     add.l D0,D0 / move.w tab(PC,D0.l),D0 / jmp tab(PC,D0.w)
     *     tab: DC.w Lcase-tab, ...
     * PeepGen fix_word_tables() goes back to DC.l with move.l / jmp (A0)
     * if the function could be over 32K.
     */
    gen_code(op_add, 4, ap1, makedreg(am_dreg));

    ap2 = makedreg(am_dreg);
    ap2->mode = am_indx2;
    ap2->preg = (enum e_am) 8;          /* PC, index .l */
    ap2->sreg = (enum e_am) 0;
    ap2->scale = 0;
    ap2->offset = makenode(en_labcon, (long) tablab, NULL);
    gen_code(op_move, 2, ap2, makedreg(am_dreg));

    ap3 = copy_addr(ap2);
    ap3->preg = (enum e_am) 9;          /* PC, index .w */
    gen_code(op_jmp, 0, ap3, NULL);

    /*
     * Make the jump table
     */

    gen_label(tablab);

    for (num = minval; num <= maxval; num++) {
        int             lab;

        st3 = NULL;
        for (st2 = stmt->s1; st2 != NULL; st2 = st2->next) {
            if (st2->stype == st_case && st2->s2 == NULL) {
                if (st2->value == num) {
                    st3 = st2;
                    break;
                }
            }
        }
        if (st3 != NULL) {
            lab = (int) st3->label;
            st3->s2 = (struct snode *) 2;
        }
        else if (defcase == NULL)
            lab = breaklab;
        else
            lab = (int) defcase->label;
        ap = make_label(lab);
        ap->offset = makenode(en_sub, makenode(en_labcon, (long) lab, NULL),
                              makenode(en_labcon, (long) tablab, NULL));
        gen_code(op_dc, 2, ap, NULL);
    }
}

void
gencase(stmt)

/*
 * generate all cases for a switch statement.
 */
    struct snode   *stmt;
{
    while (stmt != NULL) {
        if (stmt->stype == st_comment)
            genstmt(stmt);
        else {
            if (numlines(stmt->s1) > 0) {
                gen_label((int) (stmt->label));
                genstmt(stmt->s1);
            }
        }
        stmt = stmt->next;
    }
}

extern int      is_ll_expr();
extern struct enode *ll_switch_selector();

void
genxswitch(stmt)

/*
 * analyze and generate best switch statement.
 */
    struct snode   *stmt;
{
    int             oldbreak;
    int             minval, maxval, numval, val;
    struct snode   *caselab;

    oldbreak = breaklab;
    breaklab = nextlabel++;

    if (is_ll_expr(stmt->exp)) {
        /* 64-bit value: dispatch on a 32-bit selector (see Stmt.c) */
        long            none;
        int             used;

        none = 0x7FFFFFFFL;
        do {
            used = 0;
            for (caselab = stmt->s1; caselab != NULL; caselab = caselab->next)
                if (caselab->stype == st_case && caselab->s2 == NULL
                    && (long) caselab->label == none) {
                    used = 1;
                    none--;
                    break;
                }
        } while (used);
        initstack();
        stmt->exp = ll_switch_selector(stmt->exp, stmt->value,
                                       (long) stmt->label, none);
    }

    numval = 0;
    caselab = stmt->s1;

    while (numlines(caselab) > 0) {
        if (caselab->s2 == NULL) {
            val = (int) caselab->label;
            if (numval == 0) {
                minval = maxval = val;
                ++numval;
            }
            else {
                if (val > maxval)
                    maxval = val;
                if (val < minval)
                    minval = val;
                ++numval;
            }
        }
        caselab = caselab->next;
    }

    /* unsigned: INT_MIN..INT_MAX cases overflowed int and looped forever */
    if (numval > 4
        && (unsigned long) ((unsigned) maxval - (unsigned) minval)
           < 4UL * (unsigned long) numval)
        gendirswitch(stmt, minval, maxval);
    else
        genswitch(stmt);

    gencase(stmt->s1);
    gen_label(breaklab);
    breaklab = oldbreak;
}

void
genreturn(stmt)

/*
 * generate a return statement.
 */
    struct snode   *stmt;
{
    struct amode   *ap;
    struct enode   *ep;

    if (stmt != NULL && stmt->exp != NULL) {
        initstack();
        ep = stmt->exp;
        if (lastfunc->tp->btp->type == bt_double) {
            ap = gen_expr(ep, F_FREG, 8);
            make_legal(ap, F_FREG, 8);
            /*
             * Amiga soft-float return: hi/lo in D0:D1.  make_legal may
             * leave a memory EA after parking Fl2d/.FD* results - reload.
             */
            if (ap != NULL && ap->mode != am_freg) {
                load_pair(ap);
            }
        }
        else if (IS_CPLX(lastfunc->tp->btp)) {
            /*
             * C99 complex: returned in registers (float: D0 re, D1 im;
             * double: D0:D1 re, A0:A1 im), not as a pointer to a frame
             * that unlk frees.  The value expression is its address.
             */
            ap = gen_expr(ep, F_AREG, 4);
            make_legal(ap, F_AREG, 4);
            if ((int) ap->preg != 0)
                gen_code(op_move, 4, ap, makeareg((enum e_am) 0));
            freeop(ap);
            ap = makeareg((enum e_am) 0);
            ap->mode = am_ind;
            load_pair(ap);
            if (type_size(lastfunc->tp->btp) > 8) {
                gen_code(op_move, 4, make_delta(copy_addr(ap), 12),
                         makeareg((enum e_am) 1));
                gen_code(op_move, 4, make_delta(copy_addr(ap), 8),
                         makeareg((enum e_am) 0));
            }
        }
        else if (IS_SRET(lastfunc->tp->btp)) {
            /*
             * SAS/C struct return: copy the value to the caller's space,
             * whose address the caller pushed last (8(A5)), and leave
             * that address in D0.  Nothing points into this frame.
             */
            struct enode   *dst, *sz;
            long            n;

            n = (long) type_size(lastfunc->tp->btp);
            if (ep->nodetype == en_m_ref)
                ep = ep->v.p[0];
            dst = makenode(en_l_ref, (long) makenode(en_autocon, 8L,
                                                       (struct enode *) NULL),
                           (struct enode *) NULL);
            sz = makenode(en_icon, n, (struct enode *) NULL);
            ep = makenode(en_assign,
                          (long) makenode(en_m_ref, (long) dst, sz),
                          makenode(en_m_ref, (long) ep,
                                   makenode(en_icon, n,
                                            (struct enode *) NULL)));
            ap = gen_expr(ep, F_ALL, 4);
            freeop(ap);
            ap = gen_expr(makenode(en_l_ref,
                                   (long) makenode(en_autocon, 8L,
                                                   (struct enode *) NULL),
                                   (struct enode *) NULL), F_ALL, 4);
            if (ap->mode != am_dreg || ap->preg != am_none)
                gen_code(op_move, 4, ap, makedreg(am_dreg));
            freeop(ap);
        }
        else if (lastfunc->tp->btp->type == bt_longlong
                 || lastfunc->tp->btp->type == bt_ulonglong) {
            /* Return hi in D0, lo in D1 (m68k two-word convention). */
            ap = gen_expr(ep, F_ALL | F_MEM | F_IMMED, 8);
            ap = ll_to_mem(ap);
            load_pair(ap);
            freeop(ap);
        }
        else {
            ap = gen_expr(ep, F_ALL, 4);
            if (ap->mode == am_immed && ap->offset->nodetype != en_icon)
                make_legal(ap, F_AREG, 4);
            if (ap->mode != am_dreg || ap->preg != am_none)
                gen_code(op_move, 4, ap, makedreg(am_dreg));
        }
    }
    if (inline_retlab >= 0) {
        gen_code(op_bra, 0, make_label(inline_retlab), NULL);
        return;
    }
    /*
     * The epilogue goes at the end of the function, as SAS/C has it: an
     * early "if (x) return;" is then one branch to it, where an epilogue
     * at the first return needed a bra back to it from the end.
     */
    if (stmt != NULL && Options.Optimize) {
        if (retlab == -1)
            retlab = nextlabel++;
        gen_code(op_bra, 0, make_label(retlab), NULL);
        return;
    }
    /* C99 5.1.2.2.3: reaching the end of main returns 0 */
    if (stmt == NULL && lastfunc != NULL && lastfunc->tp != NULL
        && lastfunc->tp->btp != NULL && lastfunc->tp->btp->type == bt_long
        && fn_is_main_name(lastfunc->name))
        gen_code(op_moveq, 0, make_immed(0L), makedreg(am_dreg));
    if (stmt == NULL && retlab != -1 && Options.Optimize) {
        gen_label(retlab);
        retlab = -1;
    }
    if (retlab == -1) {
        retlab = nextlabel++;
        gen_label(retlab);

        if (save_mask != 0)
            gen_code(op_movem, 4, pop, make_mask(save_mask));
        gen_code(op_unlk, 0, makeareg((enum e_am) frame_areg()), NULL);

        if (Options.Stack) {
            if ( fnamelab == -1 ) {
                ap = make_label( stringlit( lastfunc->name) );
            }
            else {
                ap = make_label( fnamelab );
            }
            gen_code(op_lea, 4, ap, makeareg((enum e_am) 0));
            call_library( ".exit" );
        }

        /*
         * SAS/C __interrupt: the condition codes on return follow D0
         * (Exec interrupt servers: Z set ends the chain).  The register
         * restore above may have set them from something else.
         */
        if (lastfunc != NULL && lastfunc->tp != NULL
            && (lastfunc->tp->qualifiers & QUAL_INTERRUPT))
            gen_code(op_tst, 4, makedreg((enum e_am) 0), NULL);
        gen_code(op_rts, 0, NULL, NULL);
    }
    else
        gen_code(op_bra, 0, make_label(retlab), NULL);
}

/* deepest frame use of statement temporaries in this function */
static long gen_auto_max;

void
genstmt(stmt)

/*
 * genstmt will generate a statement and follow the next pointer until the
 * block is generated.
 */
    struct snode   *stmt;
{
    long            stmt_auto;

    while (stmt != NULL) {
        /*
         * Frame temporaries made while generating a statement (struct
         * results of calls, 64-bit and helper spills) are used only inside
         * it: give them back afterwards, so the next statement reuses the
         * space.  Nested statements do the same from their own starting
         * point, so whatever an enclosing statement still holds (a switch
         * value) stays below.  gen_auto_max keeps the deepest use for the
         * frame size.
         */
        stmt_auto = lc_auto;
        initstack();
        if (Options.Debug && stmt->line > 0 && stmt->stype != st_comment
            && stmt->stype != st_asm)
            gendline(stmt);
        switch (stmt->stype) {
        case st_comment:
            if (Options.Annote)
                gencomment(stmt);
            break;
        case st_stabn:
            break;
        case st_stabs:
            break;
        case st_asm:
            genasm(stmt);
            break;
        case st_label:
            gen_label((int) (stmt->label));
            break;
        case st_goto:
            gen_code(op_bra, 0, make_label((int) (stmt->label)), NULL);
            break;
        case st_expr:
            gen_expr(stmt->exp, F_ALL | F_NOVALUE | F_FREG,
                 natural_size(stmt->exp));
            break;
        case st_return:
            genreturn(stmt);
            break;
        case st_if:
            genif(stmt);
            break;
        case st_while:
            genwhile(stmt);
            break;
        case st_for:
            gen_for(stmt);
            break;
        case st_continue:
            gen_code(op_bra, 0, make_label(contlab), NULL);
            break;
        case st_break:
            gen_code(op_bra, 0, make_label(breaklab), NULL);
            break;
        case st_switch:
            genxswitch(stmt);
            break;
        case st_do:
            gendo(stmt);
            break;
        default:
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG - unknown statement.\n" );
#endif
            break;
        }
        if (lc_auto > gen_auto_max)
            gen_auto_max = lc_auto;
        lc_auto = stmt_auto;
        stmt = stmt->next;
    }
    initstack();
}

/* any __asm statement: it may address the frame through A5 itself */
static int
stmt_has_asm(stmt)
    struct snode   *stmt;
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (stmt->stype == st_asm)
            return 1;
        if (stmt->stype == st_goto || stmt->stype == st_label
            || stmt->stype == st_comment || stmt->stype == st_stabn
            || stmt->stype == st_stabs)
            continue;
        if (stmt_has_asm(stmt->s1))
            return 1;
        if (stmt->stype != st_for && stmt->stype != st_case
            && stmt->stype != st_switch && stmt_has_asm(stmt->s2))
            return 1;
    }
    return 0;
}

/* a label (goto target, or a case inside a nested statement)? */
static int
stmt_has_label(stmt)
    struct snode   *stmt;
{
    for (; stmt != NULL; stmt = stmt->next) {
        if (stmt->stype == st_label)
            return 1;
        if (stmt->stype == st_goto || stmt->stype == st_asm
            || stmt->stype == st_comment || stmt->stype == st_stabn
            || stmt->stype == st_stabs)
            continue;
        if (stmt_has_label(stmt->s1))
            return 1;
        if (stmt->stype != st_for && stmt->stype != st_case
            && stmt->stype != st_switch && stmt_has_label(stmt->s2))
            return 1;
    }
    return 0;
}

void
genfunc(stmt)

/*
 * generate a function body.
 */
    struct snode   *stmt;
{
    int             maxlabel;
    struct amode   *ap;
    struct amode   *ap2;
    struct ocode   *p;
    long            framesz;
    int             ra_save;

    retlab = contlab = breaklab = fnamelab = -1;
    omit_frame = 0;
    /*
     * SAS/C never links: locals are addressed from A7 and A5 is one more
     * register variable.  The frame is written as a placeholder until
     * PeepGen opt_omit_frame follows the stack depth and turns it into
     * d(A7), or back into a link A5 when A5 stayed free and that is
     * shorter (AREG_FRAME until then).  Not with -g (locals described at d(A5)), __asm statements
     * or stack checking, nor for frames past a 16-bit displacement.
     */
    frame_pseudo = Options.Optimize && Options.Frame == 5 && !Options.Debug
        && !Options.Stack && lc_auto < 30000 && !stmt_has_asm(stmt);
    dline_reset();      /* -g: each function names its own DEBUGFILE */
    inline_retlab = -1;
    save_mask = 0;

    maxlabel = nextlabel++;

    if (lc_auto & 1)    /* if frame size odd */
        ++lc_auto;  /* make it even */

    float_auto = 0;     /* No floating point temporaries */

    /*
     * Frameless leaves are applied in PeepGen opt_omit_frame after the
     * body is generated: only when there is no jsr/bsr/pea/-(A7) (except
     * prologue/epilogue movem) and no local frame slots.
     */

    if (Options.Stack) {
        ap = (struct amode *) xalloc(sizeof(struct amode));
        ap->mode = am_immed;
        ap->offset = (struct enode *) xalloc(SZ_ENODE);
        ap->offset->nodetype = en_labcon;
        ap->offset->v.i = maxlabel;
        
        fnamelab = stringlit( lastfunc->name );
        ap2 = make_label( fnamelab );

        /* .entry takes D0/A0: keep __regargs arguments safe around it */
        ra_save = (lastfunc != NULL && fn_has_regparms(lastfunc));
        if (ra_save)
            gen_code(op_movem, 4, make_mask(0x0303L), push);
        gen_code(op_move, 4, ap, makedreg((enum e_am) 0));
        gen_code(op_lea, 4, ap2, makeareg((enum e_am) 0));
        call_library( ".entry" );
        if (ra_save)
            gen_code(op_movem, 4, pop, make_mask(0x0303L));
    }

    /*
     * Placeholder displacement - patched below once lc_auto is final.
     * A forward en_labcon/#EQU was fragile: soft-float codegen for
     * double-returning functions could leave putconst with a dead
     * offset and emit the illegal "link A5,#" (seen on floatexpr).
     */
    gen_code(op_link, 0, makeareg((enum e_am) frame_areg()),
             make_immed(0L));

    /*
     * SAS/C __regargs: copy D0/D1/A0/A1 into the frame slots Func.c
     * reserved.  When optimizing, Analyze allocate() does this after its
     * movem, moving parameters it caches in registers there directly.
     */
    if (lastfunc != NULL && fn_has_regparms(lastfunc) && !Options.Optimize)
        gen_regargs_spill(lastfunc);

    /*
     * SAS/C __saveds loads A4 with the small-data base.  Only -data=near
     * addresses data through A4; otherwise __saveds needs no code.  When
     * optimizing, Analyze allocate() saves A4 with its movem.
     */
    if (!Options.Optimize && fn_saveds_near()) {
        save_mask = 1 << 12;
        gen_code(op_movem, 4, make_mask((long) save_mask), push);
        gen_load_a4();
    }

    opt1(stmt);
    gen_auto_max = lc_auto;
    genstmt(stmt);
    if (gen_auto_max > lc_auto)
        lc_auto = gen_auto_max;

    initstack();

    genreturn(NULL);

    if (lc_auto & 1)
        ++lc_auto;
    /*
     * link An,#d is only a signed 16-bit displacement.  Frames larger
     * than 32K- keep link #0 and suba.l #size,A7 (same idea as GCC m68k).
     */
    framesz = -(long) lc_auto;
    if (lc_auto <= 32760) {
        for (p = peep_head; p != NULL; p = p->fwd) {
            if (p->opcode == op_link) {
                p->oper2 = make_immed(framesz);
                break;
            }
        }
    }
    else {
        for (p = peep_head; p != NULL; p = p->fwd) {
            if (p->opcode == op_link) {
                struct ocode   *np;

                /* link already has #0 from the placeholder. */
                np = (struct ocode *) xalloc(sizeof(struct ocode));
                np->opcode = op_suba;
                np->length = 4;
                np->oper1 = make_immed((long) lc_auto);
                np->oper2 = makeareg((enum e_am) 7);
                np->fwd = p->fwd;
                np->back = p;
                if (p->fwd != NULL)
                    p->fwd->back = np;
                else
                    peep_tail = np;
                p->fwd = np;
                break;
            }
        }
    }

    nl();

    if (Options.Stack) {
        fprintf( output, "L%d\tEQU\t%d\n", maxlabel , maxparmsize+lc_auto );
    }
}
