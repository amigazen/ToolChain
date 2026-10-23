/*
 * RegArgs.c
 *
 * SAS/C parameters=register / parameters=both:
 *   __regargs and parms=register use @name (D0/D1, A0/A1).
 *   stack / __stdargs / variadic / __asm / main stay _name.
 *   parms=both emits a _name stub that loads registers and falls into @name.
 *
 * Doubles stay on the stack (AC default is IEEE soft-float, not 68881).
 * Register list is not encoded in the name - that is not a SAS/C spelling.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

extern SYM     *gsearch();
extern char    *progname;
extern int      type_size();
extern void     gen_code();
extern struct amode *makedreg();
extern struct amode *makeareg();
extern struct amode pop[];

int             proto_ellipsis = 0;

int
parse_parms_option(arg)
    char           *arg;
{
    char           *val;

    if (arg == NULL || arg[0] == '\0')
        return 0;

    if (strcmp(arg, "-rr") == 0) {
        OPT_REF(OPT_OFF_Parms) = PARMS_REGISTER;
        return 1;
    }
    if (strcmp(arg, "-rb") == 0) {
        OPT_REF(OPT_OFF_Parms) = PARMS_BOTH;
        return 1;
    }
    if (strcmp(arg, "-rs") == 0) {
        OPT_REF(OPT_OFF_Parms) = PARMS_STACK;
        return 1;
    }

    val = NULL;
    if (strncmp(arg, "-parms=", 7) == 0)
        val = arg + 7;
    else if (strncmp(arg, "-parameters=", 12) == 0)
        val = arg + 12;
    else if (strncmp(arg, "parms=", 6) == 0)
        val = arg + 6;
    else if (strncmp(arg, "parameters=", 11) == 0)
        val = arg + 11;
    else
        return 0;

    if (strcmp(val, "register") == 0 || strcmp(val, "r") == 0)
        OPT_REF(OPT_OFF_Parms) = PARMS_REGISTER;
    else if (strcmp(val, "both") == 0 || strcmp(val, "b") == 0)
        OPT_REF(OPT_OFF_Parms) = PARMS_BOTH;
    else if (strcmp(val, "stack") == 0 || strcmp(val, "s") == 0)
        OPT_REF(OPT_OFF_Parms) = PARMS_STACK;
    else {
        fprintf(AC_DIAG_STREAM,
                "%s: unknown parameters mode '%s' (stack, register, both)\n",
                progname != 0 ? progname : "ac", val);
        exit(1);
    }
    return 1;
}

int
strip_parms_options(argc, argv)
    int             argc;
    char          **argv;
{
    int             i;
    int             j;

    if (argv == NULL)
        return argc;
    j = 1;
    for (i = 1; i < argc; i++) {
        if (parse_parms_option(argv[i]))
            continue;
        argv[j] = argv[i];
        j++;
    }
    if (j < argc)
        argv[j] = NULL;
    return j;
}

int
fn_is_main_name(name)
    char           *name;
{
    if (name == NULL)
        return 0;
    return strcmp(name, "main") == 0;
}

/*
 * 0 = stack (struct / double / long long / extra args)
 * 1 = integral (D0/D1)
 * 2 = pointer (A0/A1)
 */
int
ra_kind(tp)
    TYP            *tp;
{
    int             t;

    if (tp == NULL)
        return 0;
    if (tp->type == bt_pointer && tp->val_flag != 0)
        return 0;
    t = tp->type;
    if (t == bt_pointer)
        return 2;
    if (t == bt_char || t == bt_uchar || t == bt_short || t == bt_ushort
        || t == bt_long || t == bt_unsigned || t == bt_enum || t == bt_bool)
        return 1;
    return 0;
}

int
ra_stack_slot(tp)
    TYP            *tp;
{
    int             size;

    if (tp != NULL && tp->type == bt_pointer && tp->val_flag == 0)
        return 4;
    if (tp != NULL) {
        size = type_size(tp);
        if (size <= 0)
            size = 4;
    }
    else
        size = 4;
    if (size == 1 || size == 2)
        return 4;
    return size;
}

int
ra_assign(tp, nd, na)
    TYP            *tp;
    int            *nd;
    int            *na;
{
    int             k;

    k = ra_kind(tp);
    if (k == 1 && *nd < 2) {
        *nd = *nd + 1;
        return (*nd == 1) ? RA_D0 : RA_D1;
    }
    if (k == 2 && *na < 2) {
        *na = *na + 1;
        return (*na == 1) ? RA_A0 : RA_A1;
    }
    return RA_STACK;
}

int
ra_for_param(fn_tp, want)
    TYP            *fn_tp;
    SYM            *want;
{
    SYM            *sp;
    int             nd;
    int             na;
    int             place;

    nd = 0;
    na = 0;
    if (fn_tp == NULL || want == NULL)
        return RA_STACK;
    for (sp = fn_tp->lst.head; sp != NULL; sp = sp->next) {
        place = ra_assign(sp->tp, &nd, &na);
        if (sp == want)
            return place;
    }
    return RA_STACK;
}

TYP            *
fn_type_peel(tp)
    TYP            *tp;
{
    if (tp == NULL)
        return NULL;
    if (tp->type == bt_pointer && tp->btp != NULL
        && (tp->btp->type == bt_func || tp->btp->type == bt_ifunc))
        return tp->btp;
    return tp;
}

int
fn_type_regargs(tp)
    TYP            *tp;
{
    int             mode;

    tp = fn_type_peel(tp);
    if (tp == NULL)
        return 0;
    if (tp->type != bt_func && tp->type != bt_ifunc)
        return 0;
    if (tp->qualifiers & QUAL_ASM)
        return 0;
    if (tp->qualifiers & QUAL_VARIADIC)
        return 0;
    if (tp->qualifiers & QUAL_STDARGS)
        return 0;
    if (tp->qualifiers & QUAL_REGARGS)
        return 1;
    mode = OPT_REF(OPT_OFF_Parms);
    if (mode == PARMS_REGISTER || mode == PARMS_BOTH)
        return 1;
    return 0;
}

int
fn_uses_regargs(sp)
    SYM            *sp;
{
    TYP            *tp;

    if (sp == NULL || sp->tp == NULL)
        return 0;
    /* The symbol itself must be a function, not a pointer-to-function. */
    tp = sp->tp;
    if (tp->type != bt_func && tp->type != bt_ifunc)
        return 0;
    if (fn_is_main_name(sp->name))
        return 0;
    return fn_type_regargs(tp);
}

int
fn_uses_both(sp)
    SYM            *sp;
{
    if (!fn_uses_regargs(sp))
        return 0;
    return OPT_REF(OPT_OFF_Parms) == PARMS_BOTH;
}

char
asm_name_prefix(name)
    char           *name;
{
    SYM            *sp;

    if (name == NULL)
        return '_';
    sp = gsearch(name);
    if (sp != NULL && fn_uses_regargs(sp))
        return '@';
    return '_';
}

int
ra_slot_base(sp)
    SYM            *sp;
{
    int             t;

    if (sp == NULL)
        return 0;
    if (sp->tp == NULL)
        return (int) sp->value.i;
    t = sp->tp->type;
    if (t == bt_char || t == bt_uchar || t == bt_bool)
        return (int) sp->value.i - 3;
    if (t == bt_short || t == bt_ushort)
        return (int) sp->value.i - 2;
    return (int) sp->value.i;
}

void
gen_func_lab(sp)
    SYM            *sp;
{
    if (sp == NULL || sp->name == NULL)
        return;
    if (fn_uses_both(sp))
        gen_regargs_stub(sp);
    if (fn_uses_regargs(sp))
        fprintf(output, "@%s:\n", sp->name);
    else
        fprintf(output, "_%s:\n", sp->name);
}

void
gen_regargs_stub(fn)
    SYM            *fn;
{
    SYM            *sp;
    int             off;
    int             dest;
    int             nd;
    int             na;
    int             place;
    int             src[MAX_FUNCPARMS];
    int             dst[MAX_FUNCPARMS];
    int             sz[MAX_FUNCPARMS];
    int             nleft;
    int             i;
    int             w;
    int             psz;

    if (fn == NULL || fn->name == NULL || fn->tp == NULL)
        return;

    /*
     * Stack caller: 0(A7)=return, then every argument right-to-left
     * so the first parameter sits at 4(A7).  Load the SAS/C registers
     * and compact leftover slots down to 4(A7) so @name sees the same
     * leftover frame a register caller would have pushed.
     */
    fprintf(output, "_%s:\n", fn->name);
    off = 4;
    dest = 4;
    nd = 0;
    na = 0;
    nleft = 0;
    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        psz = ra_stack_slot(sp->tp);
        place = ra_assign(sp->tp, &nd, &na);
        if (place == RA_D0)
            fprintf(output, "\tmove.l\t%d(A7),D0\n", off);
        else if (place == RA_D1)
            fprintf(output, "\tmove.l\t%d(A7),D1\n", off);
        else if (place == RA_A0)
            fprintf(output, "\tmove.l\t%d(A7),A0\n", off);
        else if (place == RA_A1)
            fprintf(output, "\tmove.l\t%d(A7),A1\n", off);
        else if (nleft < MAX_FUNCPARMS) {
            src[nleft] = off;
            dst[nleft] = dest;
            sz[nleft] = psz;
            dest += psz;
            nleft++;
        }
        off += psz;
    }
    for (i = 0; i < nleft; i++) {
        if (src[i] == dst[i])
            continue;
        for (w = 0; w < sz[i]; w += 4)
            fprintf(output, "\tmove.l\t%d(A7),%d(A7)\n",
                    src[i] + w, dst[i] + w);
    }
}

void
gen_regargs_spill(fn)
    SYM            *fn;
{
    SYM            *sp;
    int             nd;
    int             na;
    int             place;
    int             base;

    if (fn == NULL || fn->tp == NULL)
        return;
    nd = 0;
    na = 0;
    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        place = ra_assign(sp->tp, &nd, &na);
        if (place == RA_STACK)
            continue;
        base = ra_slot_base(sp);
        if (place == RA_D0)
            gen_code(op_move, 4, makedreg((enum e_am) 0),
                     make_frame_ref((long) base));
        else if (place == RA_D1)
            gen_code(op_move, 4, makedreg((enum e_am) 1),
                     make_frame_ref((long) base));
        else if (place == RA_A0)
            gen_code(op_move, 4, makeareg((enum e_am) 0),
                     make_frame_ref((long) base));
        else if (place == RA_A1)
            gen_code(op_move, 4, makeareg((enum e_am) 1),
                     make_frame_ref((long) base));
    }
}

int
ra_pop_from_type(fn_tp)
    TYP            *fn_tp;
{
    SYM            *sp;
    int             nd;
    int             na;
    int             place;
    int             popped;

    fn_tp = fn_type_peel(fn_tp);
    if (fn_tp == NULL)
        return 0;
    nd = 0;
    na = 0;
    popped = 0;
    for (sp = fn_tp->lst.head; sp != NULL; sp = sp->next) {
        place = ra_assign(sp->tp, &nd, &na);
        if (place == RA_D0) {
            gen_code(op_move, 4, pop, makedreg((enum e_am) 0));
            popped += 4;
        }
        else if (place == RA_D1) {
            gen_code(op_move, 4, pop, makedreg((enum e_am) 1));
            popped += 4;
        }
        else if (place == RA_A0) {
            gen_code(op_move, 4, pop, makeareg((enum e_am) 0));
            popped += 4;
        }
        else if (place == RA_A1) {
            gen_code(op_move, 4, pop, makeareg((enum e_am) 1));
            popped += 4;
        }
    }
    return popped;
}
