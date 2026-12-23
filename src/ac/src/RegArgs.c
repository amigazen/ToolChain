/*
 * RegArgs.c
 *
 * SAS/C parameters=register / parameters=both:
 *   __regargs and parms=register use @name (D0/D1, A0/A1).
 *   stack / __stdargs / variadic / __asm / main stay _name.
 *   When optimizing, a prototyped static function is @name too
 *   (fn_auto_ra), with a _name stub for its address.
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
long            ra_stub_beg = -1L;  /* Func.c defer: _name stub of a static */
long            ra_stub_end = -1L;
extern void     ra_stub_ref();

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
        exit(AC_FAIL);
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
    return (size + 3) & ~3;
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
    int             q;
    TYP            *fn;

    fn = fn_type_peel(tp);
    if (fn == NULL)
        return 0;
    if (fn->type != bt_func && fn->type != bt_ifunc)
        return 0;
    q = fn->qualifiers;
    /* int (* __regargs fp)(int): the keyword binds to the pointer. */
    if (fn != tp)
        q |= tp->qualifiers & QUAL_CALLCONV;
    if (q & QUAL_ASM)
        return 0;
    if (q & QUAL_VARIADIC)
        return 0;
    if (q & QUAL_STDARGS)
        return 0;
    if (q & QUAL_REGARGS)
        return 1;
    mode = OPT_REF(OPT_OFF_Parms);
    if (mode == PARMS_REGISTER || mode == PARMS_BOTH)
        return 1;
    return 0;
}

/*
 * A prototyped static function, when optimizing: every call to it by
 * name is in this file, so it takes SAS/C register arguments (@name)
 * whatever -parms says.  Its address is _name, a stub that loads the
 * registers from the stack (Func.c drops the stub if nothing uses it),
 * so a function pointer call keeps the stack convention.
 */
int
fn_auto_ra(sp)
    SYM            *sp;
{
    TYP            *tp;
    SYM            *p;

    if (sp == NULL || (tp = sp->tp) == NULL || !Options.Optimize
        || sp->storage_class != sc_static
        || (tp->type != bt_func && tp->type != bt_ifunc) || tp->kr_func
        || (tp->qualifiers & (QUAL_ASM | QUAL_VARIADIC | QUAL_STDARGS
                              | QUAL_INTERRUPT))
        || OPT_REF(OPT_OFF_Parms) != PARMS_STACK
        || fn_is_main_name(sp->name))
        return 0;
    /* no parameter in a register: nothing to gain */
    for (p = tp->lst.head; p != NULL; p = p->next)
        if (ra_kind(p->tp) != 0)
            return 1;
    return 0;
}

int             out_call_target = 0;    /* OutCode: printing a bsr/jsr target */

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
    return fn_type_regargs(tp) || fn_auto_ra(sp);
}

/* DC.l of a function's address: _name for a register-argument static */
int
fn_ptr_prefix(sp)
    SYM            *sp;
{
    if (fn_uses_regargs(sp) && !fn_auto_ra(sp))
        return '@';
    if (sp != NULL && sp->storage_class == sc_static)
        ra_stub_ref(sp->name);
    return '_';
}

int
fn_uses_both(sp)
    SYM            *sp;
{
    if (!fn_uses_regargs(sp))
        return 0;
    return OPT_REF(OPT_OFF_Parms) == PARMS_BOTH || fn_auto_ra(sp);
}

char
asm_name_prefix(name)
    char           *name;
{
    SYM            *sp;

    if (name == NULL)
        return '_';
    sp = gsearch(name);
    if (sp != NULL && fn_uses_regargs(sp)
        && (!fn_auto_ra(sp) || out_call_target))
        return '@';
    /* a static called or taken before its prototype keeps its stub */
    if (sp != NULL && sp->storage_class == sc_static)
        ra_stub_ref(sp->name);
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

/*
 * SAS/C __asm functions: register __d0..__a6 on each parameter.
 *
 * The register named for each parameter is kept in a side table keyed by
 * the parameter SYM (declproto() notes every parameter it builds, with
 * ASMREG_NONE for most), so SYM keeps its bootstrap layout.
 *
 * A definition is entered at _name with the SAS/C register convention,
 * so a function table, ROMTag or assembler caller can use it.  Its body
 * reads the parameters from those registers (fn_asm_direct; Analyze
 * ra_entry_moves).  Only a parameter in A4, A5 or the frame register
 * needs the old stub, which pushes the registers as a stack caller would
 * and calls the body compiled as a stack function under _name__asmbody.
 * A C call to a known __asm function from AC loads the registers itself
 * (Builtins.c gen_asmcall), as for #pragma libcall.
 */
struct asmreg_ent {
    SYM            *sp;
    int             reg;
};

static struct asmreg_ent *asmreg_tab = NULL;
static int      asmreg_n = 0;
static int      asmreg_cap = 0;

void
asmreg_note(sp, reg)
    SYM            *sp;
    int             reg;
{
    int             i;
    struct asmreg_ent *nt;

    if (sp == NULL)
        return;
    /* A SYM's memory can be reused: a new note replaces any old one. */
    for (i = asmreg_n - 1; i >= 0; i--) {
        if (asmreg_tab[i].sp == sp) {
            if (reg == ASMREG_NONE) {
                asmreg_tab[i] = asmreg_tab[asmreg_n - 1];
                asmreg_n--;
            }
            else
                asmreg_tab[i].reg = reg;
            return;
        }
    }
    if (reg == ASMREG_NONE)
        return;
    if (asmreg_n >= asmreg_cap) {
        asmreg_cap = asmreg_cap ? asmreg_cap * 2 : 64;
        nt = (struct asmreg_ent *) realloc((char *) asmreg_tab,
                    (unsigned) asmreg_cap * sizeof(struct asmreg_ent));
        if (nt == NULL) {
            fprintf(stderr, "AC: out of memory\n");
            exit(AC_FAIL);
        }
        asmreg_tab = nt;
    }
    asmreg_tab[asmreg_n].sp = sp;
    asmreg_tab[asmreg_n].reg = reg;
    asmreg_n++;
}

static int
asmreg_of(sp)
    SYM            *sp;
{
    int             i;

    for (i = asmreg_n - 1; i >= 0; i--) {
        if (asmreg_tab[i].sp == sp)
            return asmreg_tab[i].reg;
    }
    return ASMREG_NONE;
}

/*
 * Registers of an __asm function's parameters, in pragma numbering
 * (0-7 = D0-D7, 8-14 = A0-A6), first parameter first.  Returns the count,
 * or 0 when tp is not an __asm function whose parameters all name a
 * register (then it is called on the stack like any other).
 */
int
asm_fn_regs(tp, regs, max)
    TYP            *tp;
    int            *regs;
    int             max;
{
    TYP            *fn;
    SYM            *sp;
    int             n;
    int             r;

    if (tp == NULL)
        return 0;
    fn = fn_type_peel(tp);
    if (fn == NULL || (fn->type != bt_func && fn->type != bt_ifunc))
        return 0;
    if (!((fn->qualifiers | tp->qualifiers) & QUAL_ASM))
        return 0;
    n = 0;
    for (sp = fn->lst.head; sp != NULL; sp = sp->next) {
        r = asmreg_of(sp);
        if (r == ASMREG_NONE || n >= max)
            return 0;
        if (sp->tp != NULL && type_size(sp->tp) > 4)
            return 0;
        regs[n++] = r - ASMREG_D0;
    }
    return n;
}

/*
 * An __asm definition whose parameters can stay where they arrive: the
 * body reads them from their registers (Analyze ra_entry_moves, or
 * gen_regargs_spill without -O) under _name itself, with no stub.  A4
 * (near-data base), A5 and the frame register are set up before the
 * parameters are read, so a function using them keeps the stub.
 */
int
fn_asm_direct(fn)
    SYM            *fn;
{
    int             regs[16];
    int             n;
    int             i;
    int             j;

    if (fn == NULL || fn->tp == NULL
        || (fn->tp->type != bt_func && fn->tp->type != bt_ifunc))
        return 0;
    n = asm_fn_regs(fn->tp, regs, 16);
    if (n <= 0)
        return 0;
    for (i = 0; i < n; i++) {
        if (regs[i] < 0 || regs[i] >= 15 || regs[i] == 12 || regs[i] == 13
            || regs[i] == 8 + Options.Frame)
            return 0;
        for (j = 0; j < i; j++)
            if (regs[j] == regs[i])
                return 0;
    }
    return 1;
}

/* Does fn take parameters in registers (__regargs, or a direct __asm)? */
int
fn_has_regparms(fn)
    SYM            *fn;
{
    return fn_uses_regargs(fn) || fn_asm_direct(fn);
}

/*
 * The register parameter want of fn arrives in (0-7 = D0-D7, 8-14 =
 * A0-A6), or -1 when it comes on the stack.
 */
int
fn_param_reg(fn, want)
    SYM            *fn;
    SYM            *want;
{
    int             place;
    int             r;

    if (fn == NULL || fn->tp == NULL || want == NULL)
        return -1;
    if (fn_asm_direct(fn)) {
        r = asmreg_of(want);
        return r == ASMREG_NONE ? -1 : r - ASMREG_D0;
    }
    if (!fn_uses_regargs(fn))
        return -1;
    place = ra_for_param(fn->tp, want);
    if (place == RA_D0)
        return 0;
    if (place == RA_D1)
        return 1;
    if (place == RA_A0)
        return 8;
    if (place == RA_A1)
        return 9;
    return -1;
}

/* Mask (bit r as fn_param_reg) of every register fn's parameters use. */
long
fn_param_mask(fn)
    SYM            *fn;
{
    SYM            *sp;
    long            m;
    int             r;

    m = 0;
    if (fn == NULL || fn->tp == NULL || !fn_has_regparms(fn))
        return 0;
    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        r = fn_param_reg(fn, sp);
        if (r >= 0)
            m |= 1L << r;
    }
    return m;
}

static void
gen_asm_stub(sp, regs, n)
    SYM            *sp;
    int            *regs;
    int             n;
{
    int             i;
    int             r;

    int             up;

    fprintf(output, "_%s:\n", sp->name);
    /*
     * movem.l list,-(A7) leaves the lowest register lowest, the first
     * parameter's place: one movem (4 bytes) for 3+ registers in order.
     */
    up = n >= 3;
    for (i = 1; i < n && up; i++)
        if (regs[i] <= regs[i - 1])
            up = 0;
    if (up) {
        fprintf(output, "\tmovem.l\t");
        for (i = 0; i < n; i++)
            fprintf(output, "%s%c%d", i ? "/" : "",
                    regs[i] < 8 ? 'D' : 'A', regs[i] & 7);
        fprintf(output, ",-(A7)\n");
    }
    else
        for (i = n - 1; i >= 0; i--) {
            r = regs[i];
            fprintf(output, "\tmove.l\t%c%d,-(A7)\n",
                    r < 8 ? 'D' : 'A', r & 7);
        }
    fprintf(output, "\tbsr.w\t_%s__asmbody\n", sp->name);
    if (4 * n <= 8)
        fprintf(output, "\taddq.w\t#%d,A7\n", 4 * n);
    else
        fprintf(output, "\tlea\t%d(A7),A7\n", 4 * n);
    fprintf(output, "\trts\n");
    fprintf(output, "_%s__asmbody:\n", sp->name);
}

void
gen_func_lab(sp)
    SYM            *sp;
{
    int             regs[16];
    int             n;

    if (sp == NULL || sp->name == NULL)
        return;
    n = asm_fn_regs(sp->tp, regs, 16);
    if (n > 0 && !fn_asm_direct(sp)) {
        gen_asm_stub(sp, regs, n);
        return;
    }
    if (fn_uses_both(sp)) {
        if (fn_auto_ra(sp) && output != NULL)
            ra_stub_beg = ftell(output);
        gen_regargs_stub(sp);
        if (fn_auto_ra(sp) && output != NULL)
            ra_stub_end = ftell(output);
    }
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
     * A struct result's hidden pointer comes before them, at 4(A7), and
     * stays there for @name.
     */
    fprintf(output, "_%s:\n", fn->name);
    off = 4;
    if (IS_SRET(fn->tp->btp))
        off = 8;
    dest = off;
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
    int             r;

    if (fn == NULL || fn->tp == NULL)
        return;
    for (sp = fn->tp->lst.head; sp != NULL; sp = sp->next) {
        r = fn_param_reg(fn, sp);
        if (r < 0)
            continue;
        gen_code(op_move, 4, r < 8 ? makedreg((enum e_am) r)
                 : makeareg((enum e_am) (r - 8)),
                 make_frame_ref((long) ra_slot_base(sp)));
    }
}

/* Number of parameters ra_pop_from_type() would load into registers. */
int
ra_count_from_type(fn_tp)
    TYP            *fn_tp;
{
    SYM            *sp;
    int             nd;
    int             na;
    int             n;

    fn_tp = fn_type_peel(fn_tp);
    if (fn_tp == NULL)
        return 0;
    nd = 0;
    na = 0;
    n = 0;
    for (sp = fn_tp->lst.head; sp != NULL; sp = sp->next)
        if (ra_assign(sp->tp, &nd, &na) != RA_STACK)
            ++n;
    return n;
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
