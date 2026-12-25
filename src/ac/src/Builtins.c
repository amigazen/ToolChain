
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
 * $Log:	Builtins.c,v $
 * Revision 3.33  90/04/04  02:26:59  lionel
 * *** empty log message ***
 * 
 * Revision 3.32  90/02/03  16:22:54  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Builtins.c
 * 
 * Code generation for BUILTIN routines.
 */

#include        <stdio.h>
#include        <stdlib.h>
#include        <string.h>
#include        "C.h"
#include        "Expr.h"
#include        "Gen.h"
#include        "Cglbdec.h"

extern SYM   *gsearch();
extern struct amode *make_offset();
extern void  *xalloc();
extern struct amode *makedreg(), *makeareg();
extern struct amode *temp_data(), *temp_addr();
extern int      istemp();
extern struct amode *request_data(), *request_addr();
extern struct amode *make_immed(), *make_label();
extern struct amode *make_indx(), *make_nacon();
extern struct amode *make_mask();
extern struct amode *copy_addr();

extern struct amode push[], pop[];
extern struct amode *gen_expr();
extern void     gen_code();
extern void     freeop();
extern void     flush_regs();
extern void     make_legal();
extern void     gen_label();
extern void     validate();

static void     gen_pragma_lvo();

void            gen_strlen(), gen_strcmp(), gen_strcpy(), gen_strcat();
void            gen_memset(), gen_memcpy();

/*
 * Builtin dispatch ids replace function pointers in bfuncs_table so AC can
 * bootstrap this file without parsing (*func)() types.
 */
#define BF_STRLEN  0
#define BF_STRCMP  1
#define BF_STRCAT  2
#define BF_STRCPY  3
#define BF_BZERO   4
#define BF_BCOPY   5
#define BF_NONE   -1

struct bfuncs {
    int             args;
    char           *name;
    int             id;
};

struct bfuncs   bfuncs_table[] = {
    {4, "strlen", BF_STRLEN},
    {8, "strcmp", BF_STRCMP},
    {8, "strcat", BF_STRCAT},
    {8, "strcpy", BF_STRCPY},
    {8, "bzero", BF_BZERO},
    {12, "bcopy", BF_BCOPY},
    {0, (char *)0, BF_NONE}
};

/*
 * SAS/C inlines Amiga library calls from `#pragma libcall` / `tagcall`
 * (register setup + jsr -LVO(A6)).  The #define to __LIBCALL_foo is only
 * a marker; match the C name too so memcpy() / __builtin_memcpy() / 
 * __LIBCALL_memcpy() all emit that LVO.  -b is a separate optional
 * expansion of a few string ops into 68k loops.
 */
static int      fn_defined_here();

char *
call_basename(fname)
    char           *fname;
{
    if (fname == NULL)
        return fname;
    /*
     * A __builtin_ name the program defines itself (a fallback such as
     * static int __builtin_clz(unsigned x) for a compiler without it)
     * is an ordinary function: it keeps its own name.
     */
    if ((strncmp(fname, "__builtin_", 10) == 0
         || strncmp(fname, "__BUILTIN_", 10) == 0)
        && !fn_defined_here(fname))
        return fname + 10;
    if (strncmp(fname, "__LIBCALL_", 10) == 0)
        return fname + 10;
    if (strncmp(fname, "__SYSCALL_", 10) == 0)
        return fname + 10;
    if (strncmp(fname, "__TAGCALL_", 10) == 0)
        return fname + 10;
    if (strncmp(fname, "__FLIBCALL_", 11) == 0)
        return fname + 11;
    return fname;
}

static void
call_builtin(id, argbytes)
    int id;
    int argbytes;
{
    switch (id) {
    case BF_STRLEN:
        gen_strlen(argbytes);
        break;
    case BF_STRCMP:
        gen_strcmp(argbytes);
        break;
    case BF_STRCAT:
        gen_strcat(argbytes);
        break;
    case BF_STRCPY:
        gen_strcpy(argbytes);
        break;
    case BF_BZERO:
        gen_memset(argbytes);
        break;
    case BF_BCOPY:
        gen_memcpy(argbytes);
        break;
    default:
        break;
    }
}

void
gen_strcat(int arg)
{
    int             looplab1, looplab2;
    struct amode   *ap1, *ap2, *ap3;

    looplab1 = nextlabel++;
    looplab2 = nextlabel++;

    ap1 = request_data(0);
    ap2 = temp_addr();
    ap3 = temp_addr();

    gen_code(op_move, 4, pop, ap2); /* dest                      */
    gen_code(op_move, 4, pop, ap3); /* src                       */
    gen_code(op_move, 4, ap2, ap1); /* return the destination    */

    gen_label(looplab1);
    ap2->mode = am_ainc;
    gen_code(op_tst, 1, ap2, NULL); /* skip start of string      */
    gen_code(op_bne, 0, make_label(looplab1), NULL);

    ap2->mode = am_areg;    /* dec so it points at the 0 */
    gen_code(op_sub, 4, make_immed(1), ap2);

    ap2->mode = am_ainc;
    ap3->mode = am_ainc;

    gen_label(looplab2);
    gen_code(op_move, 1, ap3, ap2); /* src to dest until zero    */
    gen_code(op_bne, 0, make_label(looplab2), NULL);

    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
}

void
gen_strlen(int arg)
{
    int             looplab;
    struct amode   *ap1, *ap2, *ap3;

    looplab = nextlabel++;

    ap1 = request_data(0);
    ap2 = temp_addr();
    ap3 = temp_addr();

    gen_code(op_move, 4, pop, ap2); /* src               */
    gen_code(op_move, 4, ap2, ap3); /* save src          */
    gen_label(looplab);
    ap3->mode = am_ainc;
    gen_code(op_tst, 1, ap3, NULL); /* find the end      */
    gen_code(op_bne, 0, make_label(looplab), NULL);
    ap3->mode = am_areg;
    gen_code(op_sub, 4, ap2, ap3);  /* sub the front     */
    gen_code(op_sub, 4, make_immed(1), ap3);    /* sub for the '\0'  */
    gen_code(op_move, 4, ap3, ap1); /* return length     */

    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
}

void
gen_strcmp(int arg)
{
    int             looplab1, looplab2, looplab3;
    struct amode   *ap1, *ap2, *ap3, *ap4;

    looplab1 = nextlabel++;
    looplab2 = nextlabel++;
    looplab3 = nextlabel++;

    ap1 = request_data(0);
    ap2 = temp_addr();
    ap3 = temp_addr();
    ap4 = request_data(1);

    gen_code(op_move, 4, pop, ap2); /* dest                      */
    gen_code(op_move, 4, pop, ap3); /* src                       */

    gen_label(looplab1);

    ap3->mode = am_ind;
    gen_code(op_move, 1, ap3, ap1); /* fetch the source char     */

    ap2->mode = am_ainc;
    gen_code(op_cmp, 1, ap1, ap2);  /* compare with and inc dest     */
    gen_code(op_bne, 0, make_label(looplab2), NULL);

    ap3->mode = am_ainc;
    gen_code(op_tst, 1, ap3, NULL); /* If we still have string left  */
    gen_code(op_bne, 0, make_label(looplab1), NULL);

    gen_code(op_clr, 4, ap1, NULL);
    gen_code(op_bra, 0, make_label(looplab3), NULL);

    gen_label(looplab2);

    ap3->mode = am_ind;
    ap2->mode = am_adec;

    gen_code(op_move, 1, ap3, ap4); /* Fetch the source char     */
    gen_code(op_ext, 2, ap4, NULL);
    gen_code(op_ext, 4, ap4, NULL); /* extend to an integer      */

    gen_code(op_move, 1, ap2, ap1); /* Fetch the deste char      */
    gen_code(op_ext, 2, ap1, NULL);
    gen_code(op_ext, 4, ap1, NULL); /* extend to an integer      */

    gen_code(op_sub, 4, ap4, ap1);  /* compute the sign of result    */

    gen_label(looplab3);

    freeop(ap4);
    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
}

void
gen_strcpy(int arg)
{
    int             looplab;
    struct amode   *ap1, *ap2, *ap3;

    looplab = nextlabel++;

    ap1 = request_data(0);
    ap2 = temp_addr();
    ap3 = temp_addr();

    gen_code(op_move, 4, pop, ap2); /* dest              */
    gen_code(op_move, 4, pop, ap3); /* src               */
    gen_code(op_move, 4, ap2, ap1); /* return dest       */

    gen_label(looplab);

    ap2->mode = am_ainc;
    ap3->mode = am_ainc;

    gen_code(op_move, 1, ap3, ap2); /* src to dest until zero */
    gen_code(op_bne, 0, make_label(looplab), NULL);

    freeop(ap3);
    freeop(ap2);
    freeop(ap1);
}

/* Function declarations */
extern int gen_flibcall(struct enode *node, int argbytes);
extern void gen_flibcall2(struct enode *node, int argbytes, struct flibcall *ptr);
extern int gen_syscall(struct enode *node, int argbytes);
extern void gen_syscall2(struct enode *node, int argbytes, struct syscall *ptr);
extern int gen_tagcall(struct enode *node, int argbytes);
extern void gen_tagcall2(struct enode *node, int argbytes, struct tagcall *ptr);

static void
gen_named_libcall(name, argbytes)
    char           *name;
    int             argbytes;
{
    struct libcall *ptr;

    for (ptr = libpragma; ptr != NULL;
         ptr = (struct libcall *) LIBCALL_NEXT(ptr)) {
        if (strcmp(name, LIBCALL_FUNC(ptr)) == 0) {
            gen_pragma_lvo(ptr, argbytes, 0, 0);
            return;
        }
    }
}

void
gen_memset(int arg)
{
    gen_named_libcall("memset", arg);
}

void
gen_memcpy(int arg)
{
    gen_named_libcall("memcpy", arg);
}

int
gen_builtins(struct enode *node, int argbytes)
{
    char           *fname;
    struct bfuncs  *ptr;

    if (!Options.Builtin)
        return FALSE;
    if (node->v.p[0]->nodetype == en_nacon) {
        fname = call_basename(node->v.p[0]->v.sp);
        for (ptr = bfuncs_table; ptr->name != NULL; ++ptr) {
            if (strcmp(fname, ptr->name) == 0) {
                call_builtin(ptr->id, argbytes);
                return TRUE;
            }
        }
    }
    return FALSE;
}

static int
hexval(int ch)
{
    if ((ch >= '0') && (ch <= '9'))
        return( ch - '0' );
    else if ((ch >= 'a') && (ch <= 'f'))
        return( ch - 'a' + 10 );
    else if ((ch >= 'A') && (ch <= 'F'))
        return( ch - 'A' + 10 );
    return( -1 );
}

void
ref_base(char *base_name)
{
    SYM            *sp;

    /*
     * Libcall bases (CCLibBase, DOSBase, ...) are often already declared
     * extern by proto/*.h with value.i == 0.  Without marking them used,
     * list_var skips XREF and A68k reports Undefined Symbol.
     */
    sp = gsearch(base_name);
    if (sp == NULL) {
        ++global_flag;
        sp = (SYM *) xalloc(SZ_SYM);
        sp->tp = NULL;
        sp->name = base_name;
        sp->storage_class = sc_external;
        sp->storage_type = sc_external;
        sp->value.i = 1;
        insert(sp, &gsyms);
        --global_flag;
    }
    else
        sp->value.i = 1;
}

/*
 * The operand holding a pragma's library base.  A static one
 * (static struct Library *FooBase) has only a label, no _name.
 */
struct amode *
base_cell(char *base_name)
{
    SYM            *sp;

    sp = gsearch(base_name);
    if (sp != NULL && sp->storage_class == sc_static)
        return make_offset(makenode(en_labcon, sp->value.i, NULL));
    ref_base(base_name);
    return make_nacon(base_name);
}

/*
 * IEEE soft-float operation for GenFloat.  MATH_STUB (or -n) calls the
 * helper in crt/ac_ieee.lib; otherwise the library is called in place:
 *
 *   IEEE_A0  (.FDadd etc: D0:D1 op (A0))
 *            movem.l D2-D3/A6,-(A7) / movem.l (A0),D2-D3
 *   IEEE_REG (operands already in D0[/D1])
 *            move.l A6,-(A7)
 *   then     movea.l _Base,A6 / jsr -lvo(A6) / restore
 *
 * The base cell is lazy (crt/ac_ieeedb.s): no open is needed first.
 * Same registers as the helper: D0/D1/A0/A1 change, D2/D3/A6 do not.
 */
int
math_inline()
{
    int             m;

    m = OPT_REF(OPT_OFF_MathCall);
    if (m == MATH_INLINE)
        return 1;
    return (m == MATH_AUTO || m == MATH_68881) && OPT_REF(OPT_OFF_Optimize);
}

void
gen_ieee_call(helper, base, lvo, kind)
    char           *helper;
    char           *base;
    int             lvo;
    int             kind;
{
    struct amode   *a0ind;
    int             save;

    if (!math_inline()) {
        call_library(helper);
        return;
    }
    if (kind == IEEE_A0) {
        save = (1 << 2) | (1 << 3) | (1 << 14);         /* D2-D3/A6 */
        gen_code(op_movem, 4, make_mask(save), push);
        a0ind = makeareg((enum e_am) 0);
        a0ind->mode = am_ind;
        gen_code(op_movem, 4, a0ind, make_mask((1 << 2) | (1 << 3)));
    }
    else
        gen_code(op_move, 4, makeareg((enum e_am) 6), push);
    ref_base(base);
    gen_code(op_move, 4, make_nacon(base), makeareg((enum e_am) 6));
    gen_code(op_jsr, 0, make_indx(6, -(long) lvo), NULL);
    if (kind == IEEE_A0)
        gen_code(op_movem, 4, pop,
                 make_mask((1 << 2) | (1 << 3) | (1 << 14)));
    else
        gen_code(op_move, 4, pop, makeareg((enum e_am) 6));
}

static int
lvo_is_stdio_tag(fname)
    char           *fname;
{
    if (fname == NULL)
        return 0;
    if (strcmp(fname, "printf") == 0)
        return 1;
    if (strcmp(fname, "fprintf") == 0)
        return 1;
    if (strcmp(fname, "sprintf") == 0)
        return 1;
    if (strcmp(fname, "snprintf") == 0)
        return 1;
    return 0;
}

static void
lvo_move_reg(reg, off)
    int             reg;
    long            off;
{
    if (reg < 8)
        gen_code(op_move, 4, make_indx(7, off),
                 makedreg((enum e_am) reg));
    else
        gen_code(op_move, 4, make_indx(7, off),
                 makeareg((enum e_am) (reg - 8)));
}

/*
 * Bytes each argument of the call being emitted occupies on the stack,
 * first C parameter first (gen_parms pushes the list last-first).  A
 * double takes 8 and fills a register pair: SAS/C reads the NDK's
 * "IEEEDPSin 24 001" as sin(D0/D1), "IEEEDPPow 5a 0202" as (D2/D3, D0/D1).
 */
#define LVO_MAXARGS 16
static int      lvo_psize[LVO_MAXARGS];
static int      lvo_nsize;

extern int      getsize();

static void
lvo_note_sizes(node)
    struct enode   *node;
{
    struct enode   *pl;
    int             tmp[LVO_MAXARGS];
    int             n, i, sz;

    lvo_nsize = 0;
    if (node == NULL || node->v.p[1] == NULL)
        return;
    n = 0;
    for (pl = node->v.p[1]->v.p[0]; pl != NULL && n < LVO_MAXARGS;
         pl = pl->v.p[1]) {
        sz = getsize(pl->v.p[0]);
        tmp[n++] = sz == 8 ? 8 : 4;
    }
    for (i = 0; i < n; i++)
        lvo_psize[i] = tmp[n - 1 - i];
    lvo_nsize = n;
}

static int
lvo_size(i)
    int             i;
{
    return (i < lvo_nsize) ? lvo_psize[i] : 4;
}

static void     lvo_emit();

static void
gen_pragma_lvo(ptr, argbytes, is_tag, local_base)

/*
 * Shared LVO emit for libcall / syscall / flibcall / tagcall.
 *
 * SAS/C mask: last nibble = param count, next = return reg, then
 * parameters right-to-left (first param is the nibble left of return).
 * `#pragma libcall SysBase OpenLibrary 228 0902` is OpenLibrary(A1,D0).
 *
 * Tagcall last register is &remaining stack args (lea), not a value.
 * Always save A2-A6: cclib printf/memcpy smash A2 and A5.
 * Pop argbytes (everything gen_parms pushed), not count*4.
 */
    struct libcall *ptr;
    int             argbytes;
    int             is_tag;
    int             local_base;     /* base is a hidden last argument */
{
    char           *cp;
    int             i;
    int             len;
    int             num;
    int             ret;
    int             regs[16];
    long            liboffset;

    len = strlen(LIBCALL_ARGS(ptr));
    if (len < 2)
        return;
    num = hexval(LIBCALL_ARGS(ptr)[len - 1]);
    ret = hexval(LIBCALL_ARGS(ptr)[len - 2]);
    if (num < 0)
        num = 0;
    if (ret < 0)
        ret = 0;
    if (num > 15)               /* one hex digit: BltBitMap takes 11 */
        num = 15;

    /*
     * PreProc reverse_args already stored first-param-first
     * (Write 32103 -> "12303" = D1,D2,D3).  Do not reverse again.
     */
    for (i = 0; i < num; ++i) {
        if (i >= len - 2)
            regs[i] = 0;
        else
            regs[i] = hexval(LIBCALL_ARGS(ptr)[i]);
        if (regs[i] < 0)
            regs[i] = 0;
    }

    liboffset = 0L;
    cp = LIBCALL_OFF(ptr);
    if (cp != NULL && cp[0] == '0' && (cp[1] == 'x' || cp[1] == 'X'))
        cp += 2;
    if (cp != NULL) {
        while (*cp != '\0') {
            liboffset = (liboffset * 16L) + (long) hexval(*cp);
            cp++;
        }
    }
    lvo_emit(regs, num, ret, is_tag, argbytes, LIBCALL_BASE(ptr), liboffset,
             (struct enode *) NULL, local_base);
}

/*
 * Load the registers of a register-convention call from the arguments
 * gen_parms pushed, call, and pop.  regs[] is first-parameter-first in
 * pragma numbering (0-7 D0-D7, 8-15 A0-A7).  With target NULL the call is
 * jsr -liboffset(A6) with A6 = base (#pragma libcall); otherwise it is a
 * jsr to target, an SAS/C __asm function (gen_asmcall).
 */
static void
lvo_emit(regs, num, ret, is_tag, argbytes, base, liboffset, target, local_base)
    int            *regs;
    int             num;
    int             ret;
    int             is_tag;
    int             argbytes;
    char           *base;
    long            liboffset;
    struct enode   *target;
    int             local_base;     /* A6 from the last pushed slot */
{
    int             i;
    int             count;
    int             mask;
    int             reg;
    int             nload;
    long            off;

    /*
     * A2-A6 = bits 10-14.  cclib clobbers A2/A5; A6 is the lib base
     * we load below.  Also keep any D2-D7 the mask asked for: D2 is
     * callee-saved in AC as in SAS/C (temporaries are D0/D1 only).
     */
    mask = (1 << 10) | (1 << 11) | (1 << 12) | (1 << 13) | (1 << 14);
    /* The IEEE math libraries keep to the ABI: only A6 (the base) changes. */
    if (base != NULL && strncmp(base, "MathIeee", 8) == 0)
        mask = 1 << 14;
    for (i = 0; i < num; ++i) {
        reg = regs[i];
        if ((reg >= 2 && reg <= 7) || (reg >= 10 && reg <= 15))
            mask |= 1 << reg;
        /* a double's second register (D3 of D2/D3) */
        if (lvo_size(i) == 8 && reg + 1 >= 2 && reg + 1 <= 7)
            mask |= 1 << (reg + 1);
    }
    if (Options.Frame == 6)
        mask |= 1 << 14;

    count = 0;
    for (i = 0; i < 16; ++i) {
        if (mask & (1 << i))
            ++count;
    }

    if (mask != 0)
        gen_code(op_movem, 4, make_mask(mask), push);

    nload = num;
    if (is_tag && num > 0)
        nload = num - 1;
    off = 4L * (long) count;
    for (i = 0; i < nload; ++i) {
        lvo_move_reg(regs[i], off);
        if (lvo_size(i) == 8 && regs[i] < 7)
            lvo_move_reg(regs[i] + 1, off + 4);
        off += (long) lvo_size(i);
    }
    if (is_tag && num > 0) {
        reg = regs[num - 1];
        if (reg >= 8)
            gen_code(op_lea, 0, make_indx(7, off),
                     makeareg((enum e_am) (reg - 8)));
        else {
            /*
             * The tag list's address, not its first tag, in a data
             * register (AllocDosObjectTags: D2).  lea cannot target Dn.
             */
            gen_code(op_move, 4, makeareg(7), makedreg((enum e_am) reg));
            gen_code(op_add, 4, make_immed(off), makedreg((enum e_am) reg));
        }
    }

    if (target != NULL)
        gen_code(op_jsr, 0, make_offset(target), NULL);
    else {
        if (local_base)
            /*
             * SAS/C: the base named in the pragma is a local variable or
             * parameter here (struct Library *SocketBase = ...).  Expr.c
             * passed its value as a hidden argument pushed first, so it
             * is the last 4 bytes of the argument area.
             */
            gen_code(op_move, 4,
                     make_indx(7, 4L * (long) count + (long) argbytes - 4L),
                     makeareg(6));
        else
            gen_code(op_move, 4, base_cell(base), makeareg(6));
        gen_code(op_jsr, 0, make_indx(6, -liboffset), NULL);
    }

    if (ret != 0) {
        if (ret < 8)
            gen_code(op_move, 4, makedreg((enum e_am) ret),
                     makedreg((enum e_am) 0));
        else
            gen_code(op_move, 4, makeareg((enum e_am) (ret - 8)),
                     makedreg((enum e_am) 0));
    }

    if (mask != 0)
        gen_code(op_movem, 4, pop, make_mask(mask));

    if (argbytes > 0)
        gen_code(op_add, 2, make_immed((long) argbytes), makeareg(7));
    else if (num > 0)
        gen_code(op_add, 2, make_immed((long) (num * 4)), makeareg(7));
}

/* Expr.c marks a call whose pragma base is a local (hidden argument). */
static int
call_local_base(node)
    struct enode   *node;
{
    return node != NULL && node->v.p[1] != NULL
        && node->v.p[1]->nodetype == en_info && node->v.p[1]->constflag == 2;
}

/*
 * The base variable named by the #pragma libcall / flibcall / tagcall for
 * name, or NULL.  Expr.c uses it to see whether the base is a local.
 */
char           *
pragma_base_of(name)
    char           *name;
{
    struct libcall *p;
    char           *fname;

    if (name == NULL)
        return NULL;
    fname = call_basename(name);
    for (p = libpragma; p != NULL; p = (struct libcall *) LIBCALL_NEXT(p))
        if (strcmp(fname, LIBCALL_FUNC(p)) == 0)
            return LIBCALL_BASE(p);
    for (p = (struct libcall *) flibpragma; p != NULL;
         p = (struct libcall *) LIBCALL_NEXT(p))
        if (strcmp(fname, LIBCALL_FUNC(p)) == 0)
            return LIBCALL_BASE(p);
    for (p = (struct libcall *) tagpragma; p != NULL;
         p = (struct libcall *) LIBCALL_NEXT(p))
        if (strcmp(fname, LIBCALL_FUNC(p)) == 0)
            return LIBCALL_BASE(p);
    return NULL;
}

void
gen_libcall2(struct enode *node, int argbytes, struct libcall *ptr)
{
    lvo_note_sizes(node);
    gen_pragma_lvo(ptr, argbytes, 0, call_local_base(node));
}

void
gen_tagcall2(struct enode *node, int argbytes, struct tagcall *ptr)
{
    (void) node;
    lvo_nsize = 0;
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 1, call_local_base(node));
}

void
gen_flibcall2(struct enode *node, int argbytes, struct flibcall *ptr)
{
    lvo_note_sizes(node);
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 0, call_local_base(node));
}

void
gen_syscall2(struct enode *node, int argbytes, struct syscall *ptr)
{
    lvo_note_sizes(node);
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 0, 0);
}

/*
 * A C call to an SAS/C __asm function (register __d0.. parameters):
 * load its registers like a #pragma libcall and jsr to its _name entry.
 */
extern int      asm_fn_regs();

int
gen_asmcall(struct enode *node, int argbytes)
{
    SYM            *csp;
    int             regs[LVO_MAXARGS];
    int             num;

    if (node->v.p[0] == NULL || node->v.p[0]->nodetype != en_nacon
        || node->v.p[0]->v.sp == NULL)
        return FALSE;
    csp = gsearch(node->v.p[0]->v.sp);
    if (csp == NULL || csp->tp == NULL)
        return FALSE;
    num = asm_fn_regs(csp->tp, regs, LVO_MAXARGS);
    if (num <= 0)
        return FALSE;
    if (csp->storage_class == sc_external)
        csp->value.i = 1;   /* XREF it */
    lvo_note_sizes(node);
    lvo_emit(regs, num, 0, 0, argbytes, (char *) NULL, 0L, node->v.p[0], 0);
    return TRUE;
}

/*
 * A6 is in the function's prologue save (Analyze allocate) and is not a
 * register variable, so a library call need not save it.
 */
int             lvo_a6_saved = 0;

/*
 * The #pragma libcall / flibcall / syscall for a call that
 * gen_lvo_direct can load straight into registers: not a builtin or an
 * __asm function (those come first), not a tagcall, base not a local.
 * Fills regs[] (first parameter first, 0-7 D0-D7, 8-15 A0-A7), the
 * count, return register, LVO offset and base name.
 */
int
lvo_lookup(node, regs, pnum, pret, poff, pbase)
    struct enode   *node;
    int            *regs;
    int            *pnum, *pret;
    long           *poff;
    char          **pbase;
{
    char           *fname, *cp;
    struct libcall *ptr;
    struct bfuncs  *bp;
    SYM            *csp;
    int             len, num, ret, i, tmp[LVO_MAXARGS];
    long            liboffset;

    if (node == NULL || node->v.p[0] == NULL
        || node->v.p[0]->nodetype != en_nacon || call_local_base(node))
        return FALSE;
    fname = call_basename(node->v.p[0]->v.sp);
    if (Options.Builtin)
        for (bp = bfuncs_table; bp->name != NULL; ++bp)
            if (strcmp(fname, bp->name) == 0)
                return FALSE;
    csp = gsearch(node->v.p[0]->v.sp);
    if (csp != NULL && csp->tp != NULL
        && asm_fn_regs(csp->tp, tmp, LVO_MAXARGS) > 0)
        return FALSE;
    for (ptr = libpragma; ptr != NULL;
         ptr = (struct libcall *) LIBCALL_NEXT(ptr))
        if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0)
            break;
    if (ptr == NULL)
        for (ptr = (struct libcall *) flibpragma; ptr != NULL;
             ptr = (struct libcall *) LIBCALL_NEXT(ptr))
            if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0)
                break;
    if (ptr == NULL)
        return FALSE;
    len = strlen(LIBCALL_ARGS(ptr));
    if (len < 2 || LIBCALL_BASE(ptr) == NULL)
        return FALSE;
    num = hexval(LIBCALL_ARGS(ptr)[len - 1]);
    ret = hexval(LIBCALL_ARGS(ptr)[len - 2]);
    if (num < 0 || ret < 0 || num > 8 || num > len - 2)
        return FALSE;
    for (i = 0; i < num; ++i) {
        regs[i] = hexval(LIBCALL_ARGS(ptr)[i]);
        if (regs[i] < 0)
            return FALSE;
    }
    liboffset = 0L;
    cp = LIBCALL_OFF(ptr);
    if (cp != NULL && cp[0] == '0' && (cp[1] == 'x' || cp[1] == 'X'))
        cp += 2;
    if (cp != NULL)
        for (; *cp != '\0'; cp++)
            liboffset = (liboffset * 16L) + (long) hexval(*cp);
    *pnum = num;
    *pret = ret;
    *poff = liboffset;
    *pbase = LIBCALL_BASE(ptr);
    return TRUE;
}

int
gen_libcall(struct enode *node, int argbytes)
{
    char           *fname;
    struct libcall *ptr;

    if (node->v.p[0]->nodetype == en_nacon) {
        fname = call_basename(node->v.p[0]->v.sp);
        for (ptr = libpragma; ptr != NULL;
             ptr = (struct libcall *) LIBCALL_NEXT(ptr)) {
            if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0) {
                gen_libcall2(node, argbytes, ptr);
                return TRUE;
            }
        }
    }
    return FALSE;
}

int
gen_flibcall(struct enode *node, int argbytes)
{
    char           *fname;
    struct flibcall *ptr;

    if (node->v.p[0]->nodetype == en_nacon) {
        fname = call_basename(node->v.p[0]->v.sp);
        for (ptr = flibpragma; ptr != NULL;
             ptr = (struct flibcall *) LIBCALL_NEXT(ptr)) {
            if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0) {
                gen_flibcall2(node, argbytes, ptr);
                return TRUE;
            }
        }
    }
    return FALSE;
}

int
gen_syscall(struct enode *node, int argbytes)
{
    char           *fname;
    struct syscall *ptr;

    if (node->v.p[0]->nodetype == en_nacon) {
        fname = call_basename(node->v.p[0]->v.sp);
        for (ptr = syspragma; ptr != NULL;
             ptr = (struct syscall *) LIBCALL_NEXT(ptr)) {
            if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0) {
                gen_syscall2(node, argbytes, ptr);
                return TRUE;
            }
        }
    }
    return FALSE;
}

int
gen_tagcall(struct enode *node, int argbytes)
{
    char           *fname;
    struct tagcall *ptr;

    if (node->v.p[0]->nodetype == en_nacon) {
        fname = call_basename(node->v.p[0]->v.sp);
        for (ptr = tagpragma; ptr != NULL;
             ptr = (struct tagcall *) LIBCALL_NEXT(ptr)) {
            if (strcmp(fname, LIBCALL_FUNC(ptr)) == 0) {
                /* CRT _printf saves D2-D7/A2-A6; inline 9802 does not. */
                if (lvo_is_stdio_tag(fname))
                    return FALSE;
                gen_tagcall2(node, argbytes, ptr);
                return TRUE;
            }
        }
    }
    return FALSE;
}

/*
 * Inline memcpy / memset with a constant size, as SAS/C does for
 * __builtin_memcpy.  <string.h> maps memcpy() to __builtin_memcpy() (and
 * the like); a plain memcpy() call expands only under -O.  Calls that
 * cannot expand go to the library function of the plain name.
 *
 * The 68000 faults on a word or long access at an odd address, so long
 * and word moves need both addresses' parity known.  It is exact for
 * locals (frame offsets) and AC/SAS/C word-align global arrays and
 * literals; a pointer's parity is unknown.  Both odd: one byte first.
 * Unknown: byte moves up to MEMOP_BYTE_MAX, else the library call.  The
 * 68020 and up allow misaligned access, so they always use long moves.
 * Past MEMOP_EXPAND_MAX the longs go in a dbra loop.
 */
#define MEMOP_EXPAND_MAX 64
#define MEMOP_BYTE_MAX   8
#define MEMOP_LOOP_MAX   (4L * 65536L)   /* dbra counts 64K longs */

static int
memop_arg_list(plist, args)
    struct enode   *plist;
    struct enode  **args;
{
    struct enode   *chain;
    struct enode   *tmp[4];
    int             n;
    int             i;

    n = 0;
    if (plist == NULL)
        return 0;
    if (plist->nodetype == en_info)
        chain = plist->v.p[0];
    else
        chain = plist;
    while (chain != NULL && n < 4) {
        tmp[n] = chain->v.p[0];
        n++;
        chain = chain->v.p[1];
    }
    if (n != 3)
        return 0;
    for (i = 0; i < 3; i++)
        args[i] = tmp[2 - i];
    return 1;
}

/* the only argument of a one-argument call, or NULL */
static struct enode *
one_arg(plist)
    struct enode   *plist;
{
    struct enode   *chain;

    if (plist == NULL)
        return NULL;
    chain = (plist->nodetype == en_info) ? plist->v.p[0] : plist;
    if (chain == NULL || chain->v.p[1] != NULL)
        return NULL;
    return chain->v.p[0];
}

/* parity of an address expression: 0 even, 1 odd, -1 unknown */
static int
addr_parity(node)
    struct enode   *node;
{
    int             a, b;

    if (node == NULL)
        return -1;
    switch (node->nodetype) {
    case en_autocon:
    case en_icon:
        return (int) (node->v.i & 1L);
    case en_nacon:
    case en_labcon:
        return 0;
    case en_add:
        a = addr_parity(node->v.p[0]);
        b = addr_parity(node->v.p[1]);
        if (a < 0 || b < 0)
            return -1;
        return a ^ b;
    }
    return -1;
}

static int
memop_cpu020()
{
    return OPT_REF(OPT_OFF_Cpu020) >= 68020;
}

/* (An)+ copy of an address register operand */
static struct amode *
memop_ainc(ap)
    struct amode   *ap;
{
    struct amode   *p;

    p = copy_addr(ap);
    p->mode = am_ainc;
    return p;
}

/*
 * The expansion walks its pointers with (An)+: a register variable
 * (ctx in A2 for memset(ctx->buffer, 0, 56), buffer at offset 0) must
 * be walked in a scratch copy or the variable is left pointing past
 * the block.
 */
static struct amode *
memop_own(ap)
    struct amode   *ap;
{
    struct amode   *t;

    if (ap->mode != am_areg || istemp(ap))
        return ap;
    t = temp_addr();
    gen_code(op_move, 4, ap, t);
    return t;
}

/*
 * Move nbytes: longs then a word then a byte when wide, else bytes.
 * src NULL: store the pattern in data register pat (memset).
 */
static void
memop_moves(asrc, adst, pat, nbytes, wide)
    struct amode   *asrc, *adst, *pat;
    long            nbytes;
    int             wide;
{
    long            left;
    int             sz;

    left = nbytes;
    while (left > 0) {
        if (wide && left >= 4)
            sz = 4;
        else if (wide && left >= 2)
            sz = 2;
        else
            sz = 1;
        gen_code(op_move, sz, asrc != NULL ? memop_ainc(asrc) : pat,
                 memop_ainc(adst));
        left -= sz;
    }
}

/*
 * How to move nbytes between addresses of parity pd and ps (ps = pd for
 * memset): returns 0 to call the library, else 1 with *lead = bytes to
 * move singly first and *wide = longs/words for the rest.
 */
static int
memop_plan(pd, ps, nbytes, lead, wide)
    int             pd, ps;
    long            nbytes;
    int            *lead, *wide;
{
    *lead = 0;
    *wide = 1;
    if (nbytes <= 0 || nbytes > MEMOP_LOOP_MAX)
        return 0;
    if (memop_cpu020())
        return 1;
    if (pd >= 0 && pd == ps) {
        *lead = pd;
        return 1;
    }
    *wide = 0;
    if (nbytes <= MEMOP_BYTE_MAX)
        return 1;
    /*
     * Parity unknown: test it at run time (*lead -1).  Even addresses
     * take the wide moves, odd ones a byte dbra loop - cheaper than the
     * library call for every constant size (Benchwork memcpy-small).
     */
    if (nbytes > 65536L)            /* the byte loop is a word dbra */
        return 0;
    *lead = -1;
    *wide = 1;
    return 1;
}

static void     memop_emit();

/*
 * The run-time parity split for memop_plan's *lead == -1: long moves
 * when ADST (and ASRC) are even, else a dbra loop of bytes.
 */
static void
memop_emit_checked(asrc, adst, pat, nbytes)
    struct amode   *asrc, *adst, *pat;
    long            nbytes;
{
    struct amode   *t;
    int             lab_bytes, lab_done, lab_loop;

    lab_bytes = nextlabel++;
    lab_done = nextlabel++;
    t = temp_data();
    gen_code(op_move, 2, adst, t);
    gen_code(op_btst, 0, make_immed(0L), t);
    gen_code(op_bne, 0, make_label(lab_bytes), NULL);
    if (asrc != NULL) {
        gen_code(op_move, 2, asrc, t);
        gen_code(op_btst, 0, make_immed(0L), t);
        gen_code(op_bne, 0, make_label(lab_bytes), NULL);
    }
    freeop(t);
    memop_emit(asrc, adst, pat, nbytes, 1);
    gen_code(op_bra, 0, make_label(lab_done), NULL);
    gen_label(lab_bytes);
    t = temp_data();
    if (nbytes - 1 <= 127)
        gen_code(op_moveq, 0, make_immed(nbytes - 1), t);
    else
        gen_code(op_move, 4, make_immed(nbytes - 1), t);
    lab_loop = nextlabel++;
    gen_label(lab_loop);
    gen_code(op_move, 1, asrc != NULL ? memop_ainc(asrc) : pat,
             memop_ainc(adst));
    gen_code(op_dbra, 0, t, make_label(lab_loop));
    freeop(t);
    gen_label(lab_done);
}

/* memop_moves, with the longs of a large wide move in a dbra loop */
static void
memop_emit(asrc, adst, pat, nbytes, wide)
    struct amode   *asrc, *adst, *pat;
    long            nbytes;
    int             wide;
{
    struct amode   *cnt;
    long            nl;
    int             lab;

    if (!wide || nbytes <= MEMOP_EXPAND_MAX) {
        memop_moves(asrc, adst, pat, nbytes, wide);
        return;
    }
    nl = nbytes / 4;
    cnt = temp_data();
    if (nl - 1 <= 127)
        gen_code(op_moveq, 0, make_immed(nl - 1), cnt);
    else
        gen_code(op_move, 4, make_immed(nl - 1), cnt);
    lab = nextlabel++;
    gen_label(lab);
    gen_code(op_move, 4, asrc != NULL ? memop_ainc(asrc) : pat,
             memop_ainc(adst));
    gen_code(op_dbra, 0, cnt, make_label(lab));
    freeop(cnt);
    memop_moves(asrc, adst, pat, nbytes - nl * 4, 1);
}

/* |x| for int / long: tst, bpl, neg in a scratch register */
static struct amode *
gen_builtin_abs(arg, flags)
    struct enode   *arg;
    int             flags;
{
    struct amode   *ap, *t;
    int             lab;

    ap = gen_expr(arg, F_DREG, 4);
    make_legal(ap, F_DREG, 4);
    if (!ap->tempflag) {                /* a register variable */
        t = temp_data();
        gen_code(op_move, 4, ap, t);
        freeop(ap);
        ap = t;
    }
    else
        gen_code(op_tst, 4, ap, NULL);
    lab = nextlabel++;
    gen_code(op_bpl, 0, make_label(lab), NULL);
    gen_code(op_neg, 4, ap, NULL);
    gen_label(lab);
    make_legal(ap, flags, 4);
    return ap;
}

/*
 * A memcpy / memmove / memset / strcpy / strcmp / strlen call that is not
 * expanded inline calls AC's helper in crt/ac_string.s (in ac_ieee.lib)
 * instead of the C library: with cclib.library every call is an LVO jump
 * plus its argument checks (TypeOfMem), several times the cost of a short
 * copy.  The helpers take the same stack arguments.
 */
static void
memop_use_helper(node, helper)
    struct enode   *node;
    char           *helper;
{
    node->v.p[0] = makenode(en_nacon, (long) helper, NULL);
    ref_base(helper);
}

/* a function of this name defined in this file keeps its calls */
static int
fn_defined_here(fname)
    char           *fname;
{
    SYM            *sp;

    sp = gsearch(fname);
    if (sp == NULL || sp->tp == NULL)
        return 0;
    if (sp->tp->type != bt_ifunc && sp->tp->type != bt_func)
        return 0;
    return sp->storage_class == sc_global || sp->storage_class == sc_static;
}

/* the two arguments of a two-argument call, first first */
static int
two_arg_list(plist, args)
    struct enode   *plist;
    struct enode  **args;
{
    struct enode   *chain;

    if (plist == NULL)
        return 0;
    chain = (plist->nodetype == en_info) ? plist->v.p[0] : plist;
    if (chain == NULL || chain->v.p[1] == NULL || chain->v.p[1]->v.p[1] != NULL)
        return 0;
    args[0] = chain->v.p[1]->v.p[0];
    args[1] = chain->v.p[0];
    return 1;
}

/*
 * bytes strcpy copies from a string literal (up to and with its first
 * NUL), or 0 if node is not one
 */
static long
literal_size(node)
    struct enode   *node;
{
    extern struct slit *strtab;
    struct slit    *lp;

    if (node == NULL || node->nodetype != en_labcon)
        return 0;
    for (lp = strtab; lp != NULL; lp = lp->next)
        if (lp->label == node->v.i && lp->type == sconst)
            return (long) strlen(lp->str) + 1;
    return 0;
}

extern struct amode *gen_builtin_fabs();    /* GenFloat.c */

struct amode   *
try_expand_memop(node, flags)
    struct enode   *node;
    int             flags;
{
    char           *name, *fname;
    struct enode   *args[3];
    struct enode   *arg;
    struct amode   *adst;
    struct amode   *asrc;
    struct amode   *pat;
    struct amode   *result;
    long            nbytes, v;
    int             is_set, lead, wide, builtin;

    if (node == NULL || node->v.p[0] == NULL)
        return NULL;
    if (node->v.p[0]->nodetype != en_nacon)
        return NULL;
    name = node->v.p[0]->v.sp;
    fname = call_basename(name);
    if (fname == NULL)
        return NULL;
    builtin = strncmp(name, "__builtin_", 10) == 0;
    if (builtin && fname == name)
        return NULL;    /* the program's own __builtin_ function */

    if (builtin && (strcmp(fname, "abs") == 0 || strcmp(fname, "labs") == 0)) {
        if ((arg = one_arg(node->v.p[1])) == NULL)
            return NULL;
        return gen_builtin_abs(arg, flags);
    }
    if (builtin && strcmp(fname, "fabs") == 0) {
        if ((arg = one_arg(node->v.p[1])) == NULL)
            return NULL;
        return gen_builtin_fabs(arg);
    }

    /*
     * memmove expand used cmp.l dest,src / bls and copied the
     * overlapping a+1<-a case forward (a[5] became 4, not 5).
     * CRT memmove handles overlap.
     */
    if (!builtin && !Options.Optimize)
        return NULL;
    /*
     * The name may carry a prefix: a #pragma libcall makes memcpy a macro
     * for __LIBCALL_memcpy (cclib's <string.h>).
     */
    if (fn_defined_here(fname))
        return NULL;
    if (strcmp(fname, "memmove") == 0) {
        memop_use_helper(node, "__ac_memmove");
        return NULL;
    }
    if (strcmp(fname, "strcmp") == 0) {
        memop_use_helper(node, "__ac_strcmp");
        return NULL;
    }
    if (strcmp(fname, "memcmp") == 0) {
        memop_use_helper(node, "__ac_memcmp");
        return NULL;
    }
    if (strcmp(fname, "strlen") == 0) {
        memop_use_helper(node, "__ac_strlen");
        return NULL;
    }
    if (strcmp(fname, "strcpy") == 0) {
        /* strcpy(d, "literal"): a memcpy of the literal and its NUL */
        if (!two_arg_list(node->v.p[1], args)
            || (nbytes = literal_size(args[1])) <= 0
            || !memop_plan(addr_parity(args[0]), addr_parity(args[1]),
                           nbytes, &lead, &wide)) {
            memop_use_helper(node, "__ac_strcpy");
            return NULL;
        }
        is_set = 0;
    }
    else {
        is_set = strcmp(fname, "memset") == 0;
        if (!is_set && strcmp(fname, "memcpy") != 0)
            return NULL;
        if (!memop_arg_list(node->v.p[1], args))
            return NULL;
        if (args[2] == NULL || args[2]->nodetype != en_icon
            || (is_set && args[1]->nodetype != en_icon)) {
            memop_use_helper(node, is_set ? "__ac_memset" : "__ac_memcpy");
            return NULL;
        }
        nbytes = args[2]->v.i;
        if (!memop_plan(addr_parity(args[0]),
                        is_set ? addr_parity(args[0]) : addr_parity(args[1]),
                        nbytes, &lead, &wide)) {
            memop_use_helper(node, is_set ? "__ac_memset" : "__ac_memcpy");
            return NULL;
        }
    }

    flush_regs();
    adst = gen_expr(args[0], F_AREG, 4);
    make_legal(adst, F_AREG, 4);
    adst = memop_own(adst);

    /*
     * Statement memcpy is F_NOVALUE.  Saving dest via temp_addr()
     * while A0/A1 hold src/dst became move.l A0,-(A7) and never
     * popped (64K stack gone after a few thousand expands).  The
     * result register comes before the memset pattern: temporaries
     * are freed last-in first-out.
     */
    result = NULL;
    if (!(flags & F_NOVALUE)) {
        result = temp_data();
        gen_code(op_move, 4, adst, result);
    }
    asrc = NULL;
    pat = NULL;
    if (is_set) {
        v = args[1]->v.i & 0xffL;
        v |= v << 8;
        v |= v << 16;
        if (v & 0x80000000L)            /* as a 32-bit long, any host */
            v |= ~0xffffffffL;
        pat = temp_data();
        if (v >= -128L && v <= 127L)
            gen_code(op_moveq, 0, make_immed(v), pat);
        else
            gen_code(op_move, 4, make_immed(v), pat);
    }
    else {
        asrc = gen_expr(args[1], F_AREG, 4);
        make_legal(asrc, F_AREG, 4);
        asrc = memop_own(asrc);
    }
    validate(adst);
    if (result != NULL)
        validate(result);
    if (lead < 0)
        memop_emit_checked(asrc, adst, pat, nbytes);
    else {
        memop_moves(asrc, adst, pat, (long) lead, 0);
        memop_emit(asrc, adst, pat, nbytes - lead, wide);
    }
    if (asrc != NULL)
        freeop(asrc);
    if (pat != NULL)
        freeop(pat);
    freeop(adst);
    if (result == NULL)
        return make_immed(0L);
    make_legal(result, flags, 4);
    return result;
}
