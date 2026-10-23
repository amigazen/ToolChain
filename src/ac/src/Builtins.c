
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
extern void  *xalloc();
extern struct amode *makedreg(), *makeareg();
extern struct amode *temp_data(), *temp_addr();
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
char *
call_basename(fname)
    char           *fname;
{
    if (fname == NULL)
        return fname;
    if (strncmp(fname, "__builtin_", 10) == 0)
        return fname + 10;
    if (strncmp(fname, "__BUILTIN_", 10) == 0)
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
            gen_pragma_lvo(ptr, argbytes, 0);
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

static void
gen_pragma_lvo(ptr, argbytes, is_tag)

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
{
    char           *cp;
    int             i;
    int             len;
    int             count;
    int             mask;
    int             reg;
    int             num;
    int             ret;
    int             regs[8];
    int             nload;
    long            liboffset;
    long            off;

    len = strlen(LIBCALL_ARGS(ptr));
    if (len < 2)
        return;
    num = hexval(LIBCALL_ARGS(ptr)[len - 1]);
    ret = hexval(LIBCALL_ARGS(ptr)[len - 2]);
    if (num < 0)
        num = 0;
    if (ret < 0)
        ret = 0;
    num &= 0x7;
    if (num > 8)
        num = 8;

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

    /*
     * A2-A6 = bits 10-14.  cclib clobbers A2/A5; A6 is the lib base
     * we load below.  Also keep any D3-D7 the mask asked for.
     */
    mask = (1 << 10) | (1 << 11) | (1 << 12) | (1 << 13) | (1 << 14);
    for (i = 0; i < num; ++i) {
        reg = regs[i];
        if ((reg >= 3 && reg <= 7) || (reg >= 10 && reg <= 15))
            mask |= 1 << reg;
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
    for (i = 0; i < nload; ++i) {
        off = 4L * (long) (count + i);
        lvo_move_reg(regs[i], off);
    }
    if (is_tag && num > 0) {
        off = 4L * (long) (count + num - 1);
        reg = regs[num - 1];
        if (reg >= 8)
            gen_code(op_lea, 0, make_indx(7, off),
                     makeareg((enum e_am) (reg - 8)));
        else
            lvo_move_reg(reg, off);
    }

    ref_base(LIBCALL_BASE(ptr));
    gen_code(op_move, 4, make_nacon(LIBCALL_BASE(ptr)), makeareg(6));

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

    gen_code(op_jsr, 0, make_indx(6, -liboffset), NULL);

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

void
gen_libcall2(struct enode *node, int argbytes, struct libcall *ptr)
{
    (void) node;
    gen_pragma_lvo(ptr, argbytes, 0);
}

void
gen_tagcall2(struct enode *node, int argbytes, struct tagcall *ptr)
{
    (void) node;
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 1);
}

void
gen_flibcall2(struct enode *node, int argbytes, struct flibcall *ptr)
{
    (void) node;
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 0);
}

void
gen_syscall2(struct enode *node, int argbytes, struct syscall *ptr)
{
    (void) node;
    gen_pragma_lvo((struct libcall *) ptr, argbytes, 0);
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

#define MEMOP_EXPAND_MAX 32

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

static void
memop_copy_fwd(asrc, adst, nbytes)
    struct amode   *asrc;
    struct amode   *adst;
    long            nbytes;
{
    struct amode   *ps;
    struct amode   *pd;
    long            left;

    left = nbytes;
    while (left >= 4) {
        ps = copy_addr(asrc);
        pd = copy_addr(adst);
        ps->mode = am_ainc;
        pd->mode = am_ainc;
        gen_code(op_move, 4, ps, pd);
        left -= 4;
    }
    if (left >= 2) {
        ps = copy_addr(asrc);
        pd = copy_addr(adst);
        ps->mode = am_ainc;
        pd->mode = am_ainc;
        gen_code(op_move, 2, ps, pd);
        left -= 2;
    }
    if (left > 0) {
        ps = copy_addr(asrc);
        pd = copy_addr(adst);
        ps->mode = am_ainc;
        pd->mode = am_ainc;
        gen_code(op_move, 1, ps, pd);
    }
}

struct amode   *
try_expand_memop(node, flags)
    struct enode   *node;
    int             flags;
{
    char           *fname;
    struct enode   *args[3];
    struct amode   *adst;
    struct amode   *asrc;
    struct amode   *result;
    long            nbytes;

    if (node == NULL || node->v.p[0] == NULL)
        return NULL;
    if (node->v.p[0]->nodetype != en_nacon)
        return NULL;
    if (!Options.Optimize)
        return NULL;
    fname = call_basename(node->v.p[0]->v.sp);
    if (fname == NULL)
        return NULL;
    /*
     * memmove expand used cmp.l dest,src / bls and copied the
     * overlapping a+1<-a case forward (a[5] became 4, not 5).
     * CRT memmove handles overlap.
     */
    if (strcmp(fname, "memcpy") != 0)
        return NULL;
    if (!memop_arg_list(node->v.p[1], args))
        return NULL;
    if (args[2] == NULL || args[2]->nodetype != en_icon)
        return NULL;
    nbytes = args[2]->v.i;
    if (nbytes <= 0 || nbytes > MEMOP_EXPAND_MAX)
        return NULL;

    flush_regs();
    adst = gen_expr(args[0], F_AREG, 4);
    make_legal(adst, F_AREG, 4);
    asrc = gen_expr(args[1], F_AREG, 4);
    make_legal(asrc, F_AREG, 4);
    validate(adst);

    /*
     * Statement memcpy is F_NOVALUE.  Saving dest via temp_addr()
     * while A0/A1 hold src/dst became move.l A0,-(A7) and never
     * popped (64K stack gone after a few thousand expands).
     */
    if (flags & F_NOVALUE) {
        memop_copy_fwd(asrc, adst, nbytes);
        freeop(asrc);
        freeop(adst);
        return make_immed(0L);
    }

    result = temp_data();
    gen_code(op_move, 4, adst, result);
    memop_copy_fwd(asrc, adst, nbytes);
    freeop(asrc);
    freeop(adst);
    make_legal(result, flags, 4);
    return result;
}
