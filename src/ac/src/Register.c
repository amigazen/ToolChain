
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
 * $Log:	Register.c,v $
 * Revision 3.33  90/04/05  22:46:23  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:25:36  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Register.c
 * 
 * This module handles the allocation and de-allocation of temporary registers.
 * when a temporary register is allocated the stack depth is saved in the
 * field deep of the address mode structure. when validate is called on an
 * address mode structure the stack is popped until the register is restored
 * to it's pre-push value.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

void    gen_pop();

extern struct amode *make_autocon();
extern struct amode *make_delta(), *make_immed();
extern struct amode *copy_addr();
extern struct amode *makeareg(), *makedreg();
extern char    *xalloc();
extern char    *itoa();

struct amode    push[] = {{am_adec, (enum e_am) 7}},
                pop[] = {{am_ainc, (enum e_am) 7}};

int             next_data = 0, next_addr = 0, stackptr = 0;

enum e_regstate {
    sr_empty, sr_addr, sr_data, sr_float,
    sr_apush, sr_dpush, sr_fpush, sr_void, sr_void2
};

struct _stack_state {
    enum e_regstate state;
    int             deep;
};

struct _stack_state stackstate[100];

enum e_regstate datatbl[100];
enum e_regstate addrtbl[100];

void
move_stack(st, loc, index, delta)
    enum e_regstate st;
    int             loc, index, delta;
{
    struct amode   *ap, *ap2;

    ap = make_immed(delta);
    ap->mode = am_indx;
    ap->preg = (enum e_am) 7;

    switch (st) {
    case sr_addr:
    case sr_data:
        gen_code(op_move, 4, ap, push);
        stackstate[index].state = sr_void;
        break;
    case sr_float:
        ap2 = make_delta(ap, 4);
        gen_code(op_move, 4, ap2, push);
        gen_code(op_move, 4, ap2, push);
        stackstate[index].state = sr_void2;
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- case error in move_stack\n");
#endif
        break;
    }
}

void
push_stack(st, loc)
    enum e_regstate st;
    int             loc;
{
    stackstate[stackptr].state = st;
    stackstate[stackptr].deep = loc;
    ++stackptr;
}

void
pop_stack(st, loc)
    enum e_regstate st;
    int             loc;
{
    int             deep, i, index, delta;
    enum e_regstate state;

    index = -1;
    for (i = 0; i < stackptr; i++) {
        if (stackstate[i].state == st && stackstate[i].deep == loc) {
            index = i;
            break;
        }
    }
    if (index < 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "PDC-BUG: pop_stack\n");
#endif
        return;
    }
    delta = 0;
    for (i = index + 1; i < stackptr; i++) {
        switch (stackstate[i].state) {
        case sr_void:
        case sr_addr:
        case sr_data:
            delta += 4;
            break;
        case sr_float:
        case sr_void2:
            delta += 8;
        }
    }

    --stackptr;
    state = stackstate[stackptr].state;
    deep = stackstate[stackptr].deep;

    while (state != st || deep != loc) {    /* We need to fix the stack */
        switch (state) {
        case sr_void:
            gen_code(op_add, 2, make_immed(4), makeareg(7));
            break;
        case sr_void2:
            gen_code(op_add, 2, make_immed(8), makeareg(7));
            break;
        case sr_addr:
            for (i = deep + 2; i < next_addr; i += 2) {
                if (addrtbl[i] != sr_empty && addrtbl[i] != sr_void) {
                    move_stack(st, loc, index, delta);
                    ++stackptr;
                    return;
                }
            }
            gen_pop((enum e_am) (imod2(deep)), am_areg);
            addrtbl[deep] = sr_addr;
            break;
        case sr_data:
            for (i = deep + 2; i < next_data; i += 2) {
                if (datatbl[i] != sr_empty && datatbl[i] != sr_void) {
                    move_stack(st, loc, index, delta);
                    ++stackptr;
                    return;
                }
            }
            gen_pop((enum e_am) (imod2(deep)), am_dreg);
            datatbl[deep] = sr_data;
            break;
        case sr_float:
            for (i = deep + 2; i < next_data; i += 2) {
                if (datatbl[i] != sr_empty && datatbl[i] != sr_void) {
                    move_stack(st, loc, index, delta);
                    ++stackptr;
                    return;
                }
            }
            gen_pop((enum e_am) (imod2(deep)), am_freg);
            datatbl[deep] = sr_float;
            datatbl[deep + 1] = sr_float;
            break;
        }
        if (stackptr <= 0)
            break;
        else {
            --stackptr;
            state = stackstate[stackptr].state;
            deep = stackstate[stackptr].deep;
        }
    }
}

void
gen_push(reg, rmode)

/*
 * this routine generates code to push a register onto the stack
 */
    enum e_am       reg, rmode;
{
    struct amode   *ap1;

    if (rmode == am_freg) {
        gen_code(op_move, 4, makedreg((enum e_am) 1), push);
        gen_code(op_move, 4, makedreg((enum e_am) 0), push);
    }
    else {
        ap1 = (struct amode *) xalloc(sizeof(struct amode));
        ap1->preg = reg;
        ap1->mode = rmode;
        ap1->signedflag = 1;
        gen_code(op_move, 4, ap1, push);
    }
}

void
gen_pop(reg, rmode)

/*
 * generate code to pop the primary register in ap from the stack.
 */
    enum e_am       reg, rmode;
{
    struct amode   *ap1;

    if (rmode == am_freg) {
        gen_code(op_move, 4, pop, makedreg((enum e_am) 0));
        gen_code(op_move, 4, pop, makedreg((enum e_am) 1));
    }
    else {
        ap1 = (struct amode *) xalloc(sizeof(struct amode));
        ap1->preg = reg;
        ap1->mode = rmode;
        ap1->signedflag = 1;
        gen_code(op_move, 4, pop, ap1);
    }
}

void
initstack()

/*
 * this routine should be called before each expression is evaluated to make
 * sure the stack is balanced and all of the registers are marked free.
 *
 * Only sr_void / sr_void2 are still on A7.  Other leftover states are
 * allocator bookkeeping -- addq'ing them (the recent drain) walked A7
 * past the return address and crashed ac-test in print_summary.
 */
{
    while (stackptr > 0) {
        if (stackstate[stackptr - 1].state == sr_void) {
            gen_code(op_add, 2, make_immed(4), makeareg(7));
            --stackptr;
            continue;
        }
        else if (stackstate[stackptr - 1].state == sr_void2) {
            gen_code(op_add, 2, make_immed(8), makeareg(7));
            --stackptr;
            continue;
        }
        break;
    }

#if AC_DEBUG
    if (stackptr != 0)
        fprintf(AC_DIAG_STREAM, "DIAG -- Temporaries are left on the stack\n");
#endif
    next_data = 0;
    next_addr = 0;
    stackptr = 0;

    datatbl[0] = sr_empty;
    datatbl[1] = sr_empty;
    datatbl[2] = sr_empty;

    addrtbl[0] = sr_empty;
    addrtbl[1] = sr_empty;
}

struct amode   *
check_float(ap)

/*
 * Move the floating point value whose address is in "ap" into the temporary
 * stack space reserved for floating point temporaries.  "ap" could either be
 * in the floating point register D0:D1, or on the stack.
 */
    struct amode   *ap;
{
    struct amode   *ap2, *ap3;
    int             loc;

    if (ap->mode != am_freg || (int) ap->preg != 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- check_float: not a F_FREG\n");
#endif
        return (NULL);
    }

    /*
     * A fresh slot each time: with one shared slot a second call result
     * overwrote a first still in use ((double)u1 + (double)u2 + (double)u3,
     * f(x) + g(y) + h(z)).
     */
    lc_auto += 8;
    float_auto = lc_auto;       /* double temp at -float_auto(A6) */

    loc = ap->deep;

    ap3 = make_autocon(-float_auto);
    ap2 = copy_addr(ap3);

    if (datatbl[loc] == sr_float || datatbl[loc] == sr_fpush) {
        if (datatbl[loc] == sr_fpush) {
            pop_stack(sr_float, loc);
            gen_code(op_move, 4, pop, ap3);
            ap3 = make_delta(ap3, 4);
            gen_code(op_move, 4, pop, ap3);
        }
        else if (datatbl[loc] == sr_float) {
            gen_code(op_move, 4, makedreg((enum e_am) 0), ap3);
            ap3 = make_delta(ap3, 4);
            gen_code(op_move, 4, makedreg((enum e_am) 1), ap3);
        }
        loc = ap->deep;
        datatbl[loc] = sr_empty;    /* Reset status         */
        datatbl[loc + 1] = sr_empty;    /* of both halves  */
        loc = next_data - 1;
        while (loc >= 0) {  /* Find next register to alloc */
            if (datatbl[loc] != sr_empty && datatbl[loc] != sr_void)
                break;
            datatbl[next_data = loc] = sr_empty;
            --loc;
        }
        return (ap2);
    }

#if AC_DEBUG
    fprintf(AC_DIAG_STREAM, "DIAG -- check_float: not a float\n");
#endif
    return (NULL);
}

/*
 * ap1 is a pushed D0/D1 temporary and ap2, the newer one, now holds the
 * same register: validate(ap1) would pop over ap2.  For add, sub, and
 * and or, take ap1 straight from the stack into ap2 instead (the push
 * is always a longword; the low bytes of these ops do not depend on the
 * high ones).  ap2 = ap1 op ap2 then; 1 when done, ap1 freed.
 */
void            freeop();

int
validate_into(ap1, ap2, op)
    struct amode   *ap1, *ap2;
    enum e_op       op;
{
    if (ap1 == NULL || ap2 == NULL || ap1->mode != am_dreg
        || ap2->mode != am_dreg || (int) ap1->preg > 1
        || ap1->preg != ap2->preg || datatbl[ap1->deep] != sr_dpush
        || (op != op_add && op != op_sub && op != op_and && op != op_or))
        return 0;
    datatbl[ap1->deep] = sr_data;
    pop_stack(sr_data, ap1->deep);
    gen_code(op, 4, pop, ap2);
    if (op == op_sub)
        gen_code(op_neg, 4, ap2, NULL);     /* ap2 - ap1 -> ap1 - ap2 */
    freeop(ap1);
    return 1;
}

void
validate(ap)

/*
 * validate will make sure that if a register within an address mode has been
 * pushed onto the stack that it is popped back at this time.
 */
    struct amode   *ap;
{
    int             loc;

    if (ap == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- validate: NULL argument\n");
#endif
        return;
    }

    /*
     * d8(An,Dn.l) with An a register variable: only the index Dn can be
     * a temporary (GenCode gen_index_regbase); deep is the index's.
     */
    if (ap->mode == am_indx2 && (int) ap->preg > 1) {
        struct amode    ix;

        if ((int) ap->sreg > 1)
            return;
        ix = *ap;
        ix.mode = am_dreg;
        ix.preg = ap->sreg;
        validate(&ix);
        return;
    }

    switch (ap->mode) {
    case am_direct:
    case am_immed:
        return;     /* no registers used */

    case am_freg:
        if ((int) ap->preg > 0)
            return; /* not a temparary */
        loc = ap->deep;
        if (datatbl[loc] == sr_float)
            return; /* NOT on the stack */
        if (datatbl[loc] != sr_fpush) { /* ERROR in type        */
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- validate: not freg\n");
#endif
            return;
        }
        datatbl[loc] = sr_float;
        datatbl[loc + 1] = sr_float;
        pop_stack(sr_float, ap->deep);
        gen_pop(ap->preg, am_freg);
        break;

    case am_dreg:
        if ((int) ap->preg > 1)
            return; /* not a temporary */
        loc = ap->deep;
        if (datatbl[loc] == sr_data)
            return; /* NOT on the stack */
        if (datatbl[loc] != sr_dpush) { /* ERROR in type        */
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- validate: not dreg\n");
#endif
            return;
        }
        datatbl[loc] = sr_data;
        pop_stack(sr_data, ap->deep);
        gen_pop(ap->preg, am_dreg);
        break;

    default:
        if ((int) ap->preg > 1)
            return; /* not a temp register */
        loc = ap->deep;
        if (addrtbl[loc] == sr_addr)
            return; /* NOT on the stack */
        if (addrtbl[loc] != sr_apush) { /* ERROR in type        */
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- validate: not areg\n");
#endif
            return;
        }
        addrtbl[loc] = sr_addr;
        pop_stack(sr_addr, ap->deep);
        gen_pop(ap->preg, am_areg);
        break;
    }
}

int
avail_data(num)
    int             num;
{
    int             loc;

    if (num > 1 || num < 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- avail_data: error in argument\n");
#endif
        return (FALSE);
    }

    /*
     * Scan the data table (this read next_addr, and stepped by 3 from
     * the D0-D2 days): mul by inline digits smashed a live D1.
     */
    for (loc = next_data; loc >= 0; --loc)
        if (imod2(loc) == num)
            break;

    while (loc >= 0) {
        switch (datatbl[loc]) {
        case sr_data:
        case sr_float:
            return (FALSE);
        case sr_dpush:
        case sr_fpush:
            return (TRUE);
        }
        loc -= 2;
    }
    return (TRUE);
}

int
avail_addr(num)
    int             num;
{
    int             loc;

    if (num > 1 || num < 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- avail_addr: error in argument\n");
#endif
        return (FALSE);
    }

    for (loc = next_addr; loc >= 0; --loc)
        if (imod2(loc) == num)
            break;

    while (loc >= 0) {
        if (addrtbl[loc] == sr_addr)
            return (FALSE);
        if (addrtbl[loc] == sr_apush)
            return (TRUE);
        loc -= 2;
    }
    return (TRUE);
}

struct amode   *
temp_addr()

/*
 * allocate a temporary address register and return it's addressing mode.
 */
{
    struct amode   *ap;
    int             loc;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_areg;
    ap->preg = (enum e_am) (imod2(next_addr));
    ap->deep = next_addr;
    ap->tempflag = 1;   /* make_legal(F_VOL) need not copy it */
    ap->signedflag = 1;

    addrtbl[next_addr] = sr_addr;

    for (loc = next_addr - 2; loc >= 0; loc -= 2) {
        if (addrtbl[loc] != sr_void) {
            if (addrtbl[loc] == sr_addr) {
                push_stack(sr_addr, loc);
                gen_push((enum e_am) (imod2(next_addr)), am_areg);
                addrtbl[loc] = sr_apush;
            }
            break;
        }
    }

    addrtbl[++next_addr] = sr_empty;

    return ap;
}

/*
 * TRUE when temp_data() can hand out a register without spilling a
 * live temporary (same scan temp_data does).
 */
int
data_temp_free()
{
    int             loc;

    for (loc = next_data - 2; loc >= 0; loc -= 2)
        if (datatbl[loc] != sr_void)
            return datatbl[loc] != sr_data && datatbl[loc] != sr_float;
    return TRUE;
}

/* true if temp_addr() can return a register without a push */
int
addr_temp_free()
{
    int             loc;

    for (loc = next_addr - 2; loc >= 0; loc -= 2)
        if (addrtbl[loc] != sr_void)
            return addrtbl[loc] != sr_addr;
    return TRUE;
}

struct amode   *
temp_data()

/*
 * allocate a temporary data register and return it's addressing mode.
 */
{
    struct amode   *ap;
    int             loc;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_dreg;
/*
 * Temporary DATA registers are D0-D1 only (Amiga/SAS callee-saved starts
 * at D2).  Older PDC used D0-D2 via imod3; that left D2 live across jsr
 * without a movem save and broke callers that follow the Amiga ABI.
 */
    ap->preg = (enum e_am) (imod2(next_data));
    ap->deep = next_data;
    ap->tempflag = 1;   /* make_legal(F_VOL) need not copy it */
    ap->signedflag = 1;

    datatbl[next_data] = sr_data;

    for (loc = next_data - 2; loc >= 0; loc -= 2) {
        if (datatbl[loc] != sr_void) {
            if (datatbl[loc] == sr_data) {
                push_stack(sr_data, loc);
                gen_push((enum e_am) (imod2(next_data)), am_dreg);
                datatbl[loc] = sr_dpush;
            }
            else if (datatbl[loc] == sr_float) {
                if (imod2(loc) != 0)
                    --loc;
                push_stack(sr_float, loc);
                gen_push((enum e_am) 0, am_freg);
                datatbl[loc] = sr_fpush;
                datatbl[loc + 1] = sr_fpush;
            }
            break;
        }
    }

    datatbl[++next_data] = sr_empty;

    return ap;
}

struct amode   *
temp_float()

/*
 * allocate a temporary data register and return it's addressing mode. Make
 * sure the register allocated is the D0:D1 pair
 */
{
    struct amode   *ap;
    int             loc;

    while ((imod2(next_data)) != 0)    /* Find next D0:D1 pair */
        datatbl[next_data++] = sr_void;

    ap = (struct amode *) xalloc(sizeof(struct amode));
    ap->mode = am_freg;
    ap->preg = (enum e_am) (imod2(next_data));
    ap->deep = next_data;
    ap->tempflag = 1;   /* make_legal(F_VOL) need not copy it */
    ap->signedflag = 1;

    datatbl[next_data] = sr_float;

    for (loc = next_data - 2; loc >= 0; loc -= 2) {
        if (datatbl[loc] != sr_void) {
            if (datatbl[loc] == sr_data) {
                push_stack(sr_data, loc);
                gen_push((enum e_am) (imod2(next_data)), am_dreg);
                datatbl[loc] = sr_dpush;
            }
            else if (datatbl[loc] == sr_float) {
                push_stack(sr_float, loc);
                gen_push((enum e_am) (imod2(next_data)), am_freg);
                datatbl[loc] = sr_fpush;
                datatbl[loc + 1] = sr_fpush;
            }
            break;
        }
    }

    datatbl[++next_data] = sr_float;

    for (loc = next_data - 2; loc >= 0; loc -= 2) {
        if (datatbl[loc] != sr_void) {
            if (datatbl[loc] == sr_data) {
                push_stack(sr_data, loc);
                gen_push((enum e_am) (imod2(next_data)), am_dreg);
                datatbl[loc] = sr_dpush;
            }
            break;
        }
    }

    datatbl[++next_data] = sr_empty;

    return ap;
}

void
freeop(ap)

/*
 * release any temporary registers used in an addressing mode.
 */
    struct amode   *ap;
{
    int             loc;

    if (ap == NULL || ap->mode == am_immed || ap->mode == am_direct)
        return;     /* no registers used */

    if (ap->mode == am_indx2 && (int) ap->preg > 1) {
        struct amode    ix;     /* register base: free the index */

        if ((int) ap->sreg > 1)
            return;
        ix = *ap;
        ix.mode = am_dreg;
        ix.preg = ap->sreg;
        freeop(&ix);
        return;
    }

    if (ap->mode == am_dreg) {  /* DATA register        */
        if ((int) ap->preg < 2) {   /* D0:D1 temps only     */
            loc = ap->deep;
            if (loc != next_data - 1) {
#if AC_DEBUG
                fprintf(AC_DIAG_STREAM, "freeop LOC: %d   NEXT_DATA: %d\n",
                        loc, next_data);
#endif
            }
            datatbl[loc] = sr_empty;    /* Reset status         */
            loc = next_data - 1;
            while (loc >= 0) {  /* Find next register to
                         * alloc */
                if (datatbl[loc] != sr_empty && datatbl[loc] != sr_void)
                    break;
                datatbl[next_data = loc] = sr_empty;
                --loc;
            }
        }
    }
    else if (ap->mode == am_freg) { /* FLOAT register       */
        if ((int) ap->preg < 1) {   /* only 1, D0:D1        */
            loc = ap->deep;
            if (loc != next_data - 2) {
#if AC_DEBUG
                fprintf(AC_DIAG_STREAM, "freeop FLOAT: %d   NEXT_DATA: %d\n",
                        loc, next_data);
#endif
            }
            datatbl[loc] = sr_empty;    /* Reset status    */
            datatbl[loc + 1] = sr_empty;    /* of both halves  */
            loc = next_data - 1;
            while (loc >= 0) {  /* Find next register to
                         * alloc */
                if (datatbl[loc] != sr_empty && datatbl[loc] != sr_void)
                    break;
                datatbl[next_data = loc] = sr_empty;
                --loc;
            }
        }
    }
    else {          /* ADDR register        */
        if ((int) ap->preg < 2) {   /* A0:A1                */
            loc = ap->deep;
            if (loc != next_addr - 1) {
#if AC_DEBUG
                fprintf(AC_DIAG_STREAM, "freeop ADDR: %d   NEXT_DATA: %d\n",
                        loc, next_data);
#endif
            }
            addrtbl[loc] = sr_empty;    /* Reset status         */
            loc = next_addr - 1;
            while (loc >= 0) {  /* Find next register to
                         * alloc */
                if (addrtbl[loc] != sr_empty && addrtbl[loc] != sr_void)
                    break;
                addrtbl[next_addr = loc] = sr_empty;
                --loc;
            }
        }
    }
}

void
spill_addr_temps()
{
    struct amode   *ap1;
    struct amode   *ap2;

    /*
     * jsr clobbers A0/A1.  Spill live address temps so validate()
     * can reload them after the call.  px[y*w+x] kept px in A0
     * across .lmuls; HEAD used a shift for y*32 so A0 survived.
     * Must run before helper args are pushed so the spill is
     * not TOS when .lmuls reads the dividend.
     */
    ap1 = temp_addr();
    ap2 = temp_addr();
    freeop(ap2);
    freeop(ap1);
}

void
flush_regs()
{
    struct amode   *ap1, *ap2;

    /*
     * Push live temps by allocating over them, then free the new slots.
     * Only two data temps (D0-D1).  A third temp_data() reuses D0 and
     * gen_push-es the first allocation with no matching pop - seen as
     * move.l D0,-(A7) before every strcmp/strchr in getopt (ac-self
     * then exited 1 right after main).
     */
    ap1 = temp_data();
    ap2 = temp_data();

    freeop(ap2);
    freeop(ap1);

    spill_addr_temps();
}

struct amode   *
request_addr(num)
    int             num;
{
    if (num > 1 || num < 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- request_addr: num out of range\n");
#endif
        return (NULL);
    }

    while ((imod2(next_addr)) != num)
        addrtbl[next_addr++] = sr_void;

    return (temp_addr());
}

struct amode   *
request_data(num)
    int             num;
{
    if (num > 1 || num < 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- request_data: num out of range\n");
#endif
        return (NULL);
    }

    while ((imod2(next_data)) != num)
        datatbl[next_data++] = sr_void;

    return (temp_data());
}

struct amode   *
request_float(num)
    int             num;
{
    if (num != 0) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- request_float: num out of range\n");
#endif
        return (NULL);
    }

    while ((imod2(next_data)) != num)
        datatbl[next_data++] = sr_void;

    return (temp_float());
}

struct amode   *
request_reg(ap)
    struct amode   *ap;
{
    struct amode   *ap2;

    switch (ap->mode) {
    case am_direct:
    case am_immed:
        return (ap);    /* no registers used    */
    case am_freg:
        return (request_float(0));  /* floating point reg   */
    case am_dreg:
        if ((int) ap->preg < 2) {
            ap2 = request_data((int) ap->preg);
            return (ap2);   /* Data register                */
        }
        return (ap);
    case am_areg:
    default:
        if ((int) ap->preg < 2) {
            ap2 = request_addr((int) ap->preg);
            ap2->mode = ap->mode;
            ap2->offset = ap->offset;
            /* d8(A0,Dn.l*s): Dn is a register variable (gen_index_dreg) */
            ap2->sreg = ap->sreg;
            ap2->scale = ap->scale;
            return (ap2);   /* Address register             */
        }
        if (ap->mode == am_indx2 && (int) ap->sreg < 2) {
            /* register base, temporary index: claim the index again */
            ap2 = request_data((int) ap->sreg);
            ap->deep = ap2->deep;
        }
        return (ap);
    }
}
