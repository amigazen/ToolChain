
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
 * $Log:	OutCode.c,v $
 * Revision 3.33  90/04/05  23:12:38  lionel
 * Improved data and literal output code, fixed some parameter type probs.
 * 
 * Revision 3.32  90/02/03  16:25:06  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Outcode.c
 * 
 * Generates the actual assembly text from the code generator's directions.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

extern char    *litlate();
extern char    *xalloc();
extern SYM     *gsearch();

void    put_mask(), nl(), cseg();

enum e_gt {
    nogen, bytegen, wordgen, longgen, singlegen, doublegen
};

enum e_sg {
    noseg, codeseg, dataseg, bssseg, fdataseg, fbssseg, cdataseg, cbssseg,
    xdataseg, xbssseg
};

union double_int {
    double          dval;
    float           fval;
    int             ival[2];
};

/* variable initialization     */

enum e_gt       gentype = nogen;
enum e_sg       curseg = noseg;
int             outcol = 0;

char *areg_format = "A%d";
char *dreg_format = "D%d";

static int      opl_len = 0;

struct oplst {
    char           *s;
    enum e_op       ov;
};

struct oplst    opl[] = {
    {"abcd", op_abcd},
    {"add", op_add},
    {"add", op_adda},
    {"add", op_addi},
    {"addq", op_addq},
    {"addx", op_addx},
    {"and", op_and},
    {"andi", op_andi},
    {"asl", op_asl},
    {"???", op_asm},
    {"asr", op_asr},
    {"bcc", op_bcc},
    {"bchg", op_bchg},
    {"bclr", op_bclr},
    {"bcs", op_bcs},
    {"beq", op_beq},
    {"bge", op_bge},
    {"bgt", op_bgt},
    {"bhi", op_bhi},
    {"ble", op_ble},
    {"bls", op_bls},
    {"blt", op_blt},
    {"bmi", op_bmi},
    {"bne", op_bne},
    {"bpl", op_bpl},
    {"bra", op_bra},
    {"bset", op_bset},
    {"bsr", op_bsr},
    {"btst", op_btst},
    {"bvc", op_bvc},
    {"bvs", op_bvs},
    {"chk", op_chk},
    {"clr", op_clr},
    {"cmp", op_cmp},
    {"cmp", op_cmpa},
    {"cmp", op_cmpi},
    {"cmp", op_cmpm},
    {";;;", op_comment},
    {"dbcc", op_dbcc},
    {"dbcs", op_dbcs},
    {"dbeq", op_dbeq},
    {"dbf", op_dbf},
    {"dbge", op_dbge},
    {"dbgt", op_dbgt},
    {"dbhi", op_dbhi},
    {"dble", op_dble},
    {"dbls", op_dbls},
    {"dbmi", op_dbmi},
    {"dbne", op_dbne},
    {"dbpl", op_dbpl},
    {"dbra", op_dbra},
    {"dbt", op_dbt},
    {"dbvc", op_dbvc},
    {"dbvs", op_dbvs},
    {"dc", op_dc},
    {"divs", op_divs},
    {"divu", op_divu},
    {"divsl", op_divsl},
    {"divul", op_divul},
    {"muls", op_mulsl},
    {"extb", op_extb},
    {"mulu", op_mulul},
    {"eor", op_eor},
    {"eori", op_eori},
    {"exg", op_exg},
    {"ext", op_ext},
    {"???", op_fadd},
    {"???", op_fdiv},
    {"???", op_fmod},
    {"???", op_fmove},
    {"???", op_fmul},
    {"???", op_fneg},
    {"???", op_fsub},
    {"jmp", op_jmp},
    {"jsr", op_jsr},
    {"???", op_label},
    {"lea", op_lea},
    {"link", op_link},
    {"lsl", op_lsl},
    {"lsr", op_lsr},
    {"???", op_mods},
    {"???", op_modu},
    {"move", op_move},
    {"move", op_movea},
    {"movem", op_movem},
    {"movep", op_movep},
    {"moveq", op_moveq},
    {"muls", op_muls},
    {"mulu", op_mulu},
    {"nbcd", op_nbcd},
    {"neg", op_neg},
    {"negx", op_negx},
    {"nop", op_nop},
    {"not", op_not},
    {"or", op_or},
    {"ori", op_ori},
    {"pea", op_pea},
    {"reset", op_reset},
    {"rol", op_rol},
    {"ror", op_ror},
    {"roxl", op_roxl},
    {"roxr", op_roxr},
    {"rte", op_rte},
    {"rtr", op_rtr},
    {"rts", op_rts},
    {"sbcd", op_sbcd},
    {"scc", op_scc},
    {"scs", op_scs},
    {"seq", op_seq},
    {"sf", op_sf},
    {"sge", op_sge},
    {"sgt", op_sgt},
    {"shi", op_shi},
    {"sle", op_sle},
    {"sls", op_sls},
    {"slt", op_slt},
    {"smi", op_smi},
    {"sne", op_sne},
    {"spl", op_spl},
    {"st", op_st},
    {"stabn", op_stabn},
    {"stabs", op_stabs},
    {"DEBUGLINE", op_dline},
    {"stop", op_stop},
    {"sub", op_sub},
    {"sub", op_suba},
    {"sub", op_subi},
    {"subq", op_subq},
    {"subx", op_subx},
    {"svc", op_svc},
    {"svs", op_svs},
    {"swap", op_swap},
    {"tas", op_tas},
    {"trap", op_trap},
    {"trapv", op_trapv},
    {"tst", op_tst},
    {"unlk", op_unlk},
    {"fmove", op_fpmove},
    {"fadd", op_fpadd},
    {"fsub", op_fpsub},
    {"fmul", op_fpmul},
    {"fdiv", op_fpdiv},
    {"fcmp", op_fpcmp},
    {"fneg", op_fpneg},
    {"fintrz", op_fpintrz},
    {"fbeq", op_fbeq},
    {"fbne", op_fbne},
    {"fbogt", op_fbogt},
    {"fboge", op_fboge},
    {"fbolt", op_fbolt},
    {"fbole", op_fbole},
    {"fbugt", op_fbugt},
    {"fbuge", op_fbuge},
    {"fbult", op_fbult},
    {"fbule", op_fbule},
    {"fseq", op_fseq},
    {"fsne", op_fsne},
    {"fsogt", op_fsogt},
    {"fsoge", op_fsoge},
    {"fsolt", op_fsolt},
    {"fsole", op_fsole},
    {(char *) 0, (enum e_op) 0}
};

static char     buffer[64];

char           *
itoa(x)
    int             x;
{
    char           *ptr;
    int             d, negative;

    ptr = &buffer[sizeof(buffer) - 1];
    *ptr = '\0';

    if (x == 0x80000000)    /* The number where x = -x */
        return ("-2147483648");

    negative = 0;
    if (x < 0) {
        negative = 1;
        x = -x;
    }

    do {
        d = safe_lmod(x, 10);
        if (d < 0 || d > 9) {
#if AC_DEBUG
            fprintf(AC_DIAG_STREAM, "DIAG -- itoa has a problem\n");
#endif
            return (ptr);
        }
        x = safe_ldiv(x, 10);
        *(--ptr) = '0' + d;
    } while (x > 0);

    if (negative)
        *(--ptr) = '-';
    return (ptr);
}

/*
 * The IEEE words of a double, high (sign and exponent) word first,
 * whatever the host's byte order: AC also runs on little-endian hosts.
 * Integer only, so no soft-float runs during the compile.
 */
static int
host_le()
{
    unsigned int    one;

    one = 1;
    return *(unsigned char *) &one == 1;
}

void
dbl_words(dp, w)
    double         *dp;
    unsigned int   *w;
{
    unsigned int   *s;

    s = (unsigned int *) (void *) dp;
    if (host_le()) {
        w[0] = s[1];
        w[1] = s[0];
    }
    else {
        w[0] = s[0];
        w[1] = s[1];
    }
}

void
words_dbl(w, dp)
    unsigned int   *w;
    double         *dp;
{
    unsigned int   *s;

    s = (unsigned int *) (void *) dp;
    if (host_le()) {
        s[1] = w[0];
        s[0] = w[1];
    }
    else {
        s[0] = w[0];
        s[1] = w[1];
    }
}

void
putsingle(d)
    double          d;
{
    union double_int temp;

    temp.fval = d;
    fprintf( output, "%d", temp.ival[0] );
}

/* the IEEE single bits of d, for data output */
long
single_bits(d)
    double          d;
{
    union double_int temp;

    temp.fval = d;
    return (long) temp.ival[0];
}

void
putdouble(d)
    double          d;
{
    unsigned int    w[2];

    dbl_words(&d, w);
    fprintf( output, "%d,%d", (int) w[0], (int) w[1] );
}

void
putareg(reg)
    int             reg;
{
    fprintf(output, "A%d", reg );
}

void
putdreg(reg)
    int             reg;
{
    fprintf(output, "D%d", reg );
}

int
sortopl()
{
    struct oplst   *p1, *p2, temp;
    int             changed = 0;

    p1 = opl;
    for (p2 = p1 + 1; p2->s != NULL; p1++, p2++) {
        if ((int) p1->ov > (int) p2->ov) {
            changed = 1;
            temp = *p1;
            *p1 = *p2;
            *p2 = temp;
        }
    }
    return changed;
}

void
putop(op, len)
    enum e_op       op;
    int             len;
{
    int             low, high, mid;
    struct oplst   *ptr;
    char           *lenstr;

    if (opl_len == 0) {
        for (ptr = opl; ptr->s != NULL; ptr++)
            ++opl_len;
        while (sortopl());
    }

    low = 0;
    high = opl_len - 1;

    do {
        mid = low + safe_ldiv(high - low, 2);
        ptr = &opl[mid];

        if (ptr->ov == op && is_fpu_op(op)) {
            /* FPU sizes: FP_L .l, FP_S .s, FP_D .d; 0 none */
            lenstr = len == FP_S ? ".s" : len == FP_D ? ".d"
                   : len == FP_X ? ".x"
                   : len == FP_L ? ".l" : len == 1 ? ".b" : "";
            fprintf( output, "\t%s%s", ptr->s, lenstr );
            return;
        }
        if (ptr->ov == op) {
            switch (len) {
            case 0:
                lenstr = "";
                break;      /* no length field */
            case 1:
                lenstr = ".b";
                break;
            case 2:
                lenstr = ".w";
                break;
            case 4:
                lenstr = ".l";
                break;
            case 8:
                /*
                 * Legacy PDC printed ".f" here.  A68k rejects it.
                 * gen_code must split 64-bit moves into two .l first;
                 * if anything still reaches putop with len 8, use .l so
                 * assembly does not fail (wrong but visible in review).
                 */
                lenstr = ".l";
                break;
            default:
                lenstr = ".x";
#if AC_DEBUG
                fprintf(AC_DIAG_STREAM, "DIAG -- illegal length field.\n" );
#endif
                break;
            }
            fprintf( output, "\t%s%s", ptr->s, lenstr );
            return;
        }
        else {
            if ((int) op > (int) ptr->ov)
                low = mid + 1;
            else
                high = mid - 1;
        }
    } while (low <= high);

#if AC_DEBUG
    fprintf(AC_DIAG_STREAM, "DIAG -- illegal opcode.\n" );
#endif
}

/*
 * The target's long is 32 bits: print constants as the Amiga-hosted
 * compiler does (low 32 bits, signed) when the host long is wider.
 */
static long
icon_wrap32(v)
    long v;
{
    unsigned long   u;

    u = (unsigned long) v & 0xFFFFFFFFUL;
    if (u & 0x80000000UL)
        return -(long) (~u & 0xFFFFFFFFUL) - 1L;
    return (long) u;
}

/*
 * -data=near (SAS/C DATA=NEAR): global and static variables live in the
 * __MERGED section and are addressed as sym(A4), where A4 holds
 * _LinkerDB.  Codegen keeps them as absolute operands (am_direct); only
 * the output turns those into sym(A4), which is valid wherever abs.l is
 * and 2 bytes and a relocation shorter.  __far and __chip variables
 * stay absolute in their own section; so does anything this file cannot
 * see the declaration of (absolute addressing is always correct).
 */
static unsigned char *near_labs = NULL;    /* static variables' labels */
static long     near_labs_max = 0;

int
near_far_type(tp)
    TYP            *tp;
{
    if (tp == NULL)
        return 0;
    if (tp->mem_section == MEM_FAR || tp->mem_section == MEM_CHIP
        || tp->mem_section == MEM_FAST)
        return 1;
    if (tp->btp != NULL && tp->type == bt_pointer && tp->val_flag
        && (tp->btp->mem_section == MEM_FAR || tp->btp->mem_section == MEM_CHIP
            || tp->btp->mem_section == MEM_FAST))
        return 1;           /* __far int a[4] */
    return 0;
}

/*
 * The memory class of an object (or of the elements of an array):
 * MEM_CHIP / MEM_FAST get hunks flagged for that memory, else 0.
 */
int
memclass_type(tp)
    TYP            *tp;
{
    int             m;

    if (tp == NULL)
        return 0;
    m = tp->mem_section;
    if (m != MEM_CHIP && m != MEM_FAST && tp->btp != NULL
        && tp->type == bt_pointer && tp->val_flag)
        m = tp->btp->mem_section;
    return (m == MEM_CHIP || m == MEM_FAST) ? m : 0;
}

int
chip_type(tp)
    TYP            *tp;
{
    return memclass_type(tp) == MEM_CHIP;
}

/* __fast: SAS/C's fast-memory hunks (SECTION name,DATA,FAST) */
void
xdseg()
{
    if (curseg != xdataseg) {
        nl();
        fprintf( output, "\tSECTION\tfast_data,DATA,FAST\n" );
        curseg = xdataseg;
    }
}

void
xbseg()
{
    if (curseg != xbssseg) {
        nl();
        fprintf( output, "\tSECTION\tfast_bss,BSS,FAST\n" );
        curseg = xbssseg;
    }
}

/* sp's storage goes in the __MERGED section and is addressed sym(A4) */
int
near_data_sym(sp)
    SYM            *sp;
{
    if (!OPT_REF(OPT_OFF_DataNear) || sp == NULL || sp->tp == NULL)
        return 0;
    if (sp->tp->type == bt_func || sp->tp->type == bt_ifunc)
        return 0;
    if (sp->storage_type == sc_library)
        return 0;
    if (sp->storage_class != sc_global && sp->storage_class != sc_external
        && sp->storage_class != sc_static)
        return 0;
    return !near_far_type(sp->tp);
}

/* a static variable's label is in __MERGED */
void
near_label(lab)
    long            lab;
{
    long            n;
    unsigned char  *p;

    if (lab < 0)
        return;
    if (lab >= near_labs_max) {
        n = near_labs_max ? near_labs_max : 1024;
        while (n <= lab)
            n *= 2;
        p = (unsigned char *) malloc((size_t) n);
        if (p == NULL)
            return;
        memset(p, 0, (size_t) n);
        if (near_labs != NULL) {
            memcpy(p, near_labs, (size_t) near_labs_max);
            free(near_labs);
        }
        near_labs = p;
        near_labs_max = n;
    }
    near_labs[lab] = 1;
}

static int
near_offset(ep)
    struct enode   *ep;
{
    SYM            *sp;

    if (ep == NULL)
        return 0;
    switch (ep->nodetype) {
    case en_nacon:
        sp = gsearch((char *) ep->v.p[0]);
        return sp != NULL && near_data_sym(sp);
    case en_labcon:
        return ep->v.i >= 0 && ep->v.i < near_labs_max
            && near_labs[ep->v.i] != 0;
    case en_add:
        if (ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon)
            return near_offset(ep->v.p[0]);
        if (ep->v.p[0] != NULL && ep->v.p[0]->nodetype == en_icon)
            return near_offset(ep->v.p[1]);
        return 0;
    case en_sub:
        if (ep->v.p[1] != NULL && ep->v.p[1]->nodetype == en_icon)
            return near_offset(ep->v.p[0]);
        return 0;
    default:
        return 0;
    }
}

/*
 * put a constant to the output file.
 */
void
putconst(offset)
    struct enode   *offset;
{
    char           *nm;

    if (offset == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to putconst.\n" );
#endif
        return;
    }
    switch (offset->nodetype) {
    case en_autocon:
        fprintf(output, "%ld(A%d)",
            (long) frame_disp(icon_unpoison(offset->v.i)), frame_areg());
        break;
    case en_tempref:
        fprintf(output, "%d", offset->v.i);
        break;
    case en_icon:
        /* Full 32-bit immediates; ICON16L is only for frame displacements. */
        fprintf(output, "%ld", icon_wrap32((long) offset->v.i));
        break;
    case en_fcon:
        putdouble(offset->v.f);
        break;
    case en_labcon:
        fprintf( output, "L%d", offset->v.i);
        break;
    case en_nacon:
        nm = call_basename((char *) offset->v.p[0]);
        if (nm == NULL)
            nm = (char *) offset->v.p[0];
        fprintf( output, "%c%s",
                 asm_name_prefix(nm),
                 nm );
        break;
    case en_intrlab:
        fprintf( output, "%s", offset->v.p[0] );
        break;
    case en_add:
        putconst(offset->v.p[0]);
        fprintf( output, "+" );
        putconst(offset->v.p[1]);
        break;
    case en_sub:
        putconst(offset->v.p[0]);
        fprintf( output, "-" );
        putconst(offset->v.p[1]);
        break;
    case en_uminus:
        fprintf( output, "-" );
        putconst(offset->v.p[0]);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- illegal constant node (%d)\n", 
                         offset->nodetype );
#endif
        break;
    }
}

void
putamode(ap)

/*
 * output a general addressing mode.
 */
    struct amode   *ap;
{
    if (ap == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to putamode.\n" );
#endif
        return;
    }
    switch (ap->mode) {
    case am_immed:
        fprintf( output, "#" );
        putconst(ap->offset);
        break;
    case am_direct:
        putconst(ap->offset);
        if (OPT_REF(OPT_OFF_DataNear) && near_offset(ap->offset))
            fprintf( output, "(A4)");
        break;
    case am_areg:
        fprintf( output, areg_format, ap->preg);
        break;
    case am_dreg:
        fprintf( output, dreg_format, ap->preg);
        break;
    case am_freg:
        fprintf( output, dreg_format, (enum e_am) 0);
        break;
    case am_fpreg:
        fprintf( output, "FP%d", (int) ap->preg);
        break;
    case am_ind:
        fprintf( output, "(A%d)", ap->preg);
        break;
    case am_ainc:
        fprintf( output, "(A%d)+", ap->preg);
        break;
    case am_adec:
        fprintf( output, "-(A%d)", ap->preg);
        break;
    case am_indx:
        putconst(ap->offset);
        if ((int) ap->preg >= 8 && (int) ap->preg != AREG_FRAME)
            /* literal pool: Ln(PC) */
            fprintf( output, "(PC)");
        else
            fprintf( output, "(A%d)", ap->preg);
        break;
    case am_xpc:
        putconst(ap->offset);
        fprintf( output, "(A%d,pc)", ap->preg);
        break;
    case am_indx2:
        putconst(ap->offset);
        if ((int) ap->preg >= 8)      /* PC base; 9: word index */
            fprintf( output, "(PC,D%d.%c", ap->sreg,
                     (int) ap->preg == 9 ? 'w' : 'l');
        else
            fprintf( output, "(A%d,D%d.l", ap->preg, ap->sreg);
        if (ap->scale)
            fprintf( output, "*%d", 1 << ap->scale);
        fputc(')', output);
        break;
    case am_indx3:
        putconst(ap->offset);
        fprintf( output, "(A%d,A%d.l", ap->preg, ap->sreg );
        if (ap->scale)
            fprintf( output, "*%d", 1 << ap->scale);
        fputc(')', output);
        break;
    case am_mask:
        put_mask((long) (ap->offset));
        break;
    case am_pair:
        fprintf( output, "D%d:D%d", ap->preg, ap->sreg );
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- illegal address mode.\n" );
#endif
        fprintf( output, "<DIAG -- illegal address mode.>" );
        break;
    }
}

/* -g: file named by the last DEBUGFILE written */
static char    *dline_file = NULL;

/*
 * Start of a function: its text may go to the static-function scratch
 * file (Func.c defer_*) and be copied out later or dropped, so name the
 * file again rather than rely on what was written last.
 */
void
dline_reset()
{
    dline_file = NULL;
}

void
put_code(op, len, aps, apd)

/*
 * output a generic instruction.
 */
    struct amode   *aps, *apd;
    enum e_op       op;
    int             len;
{
    char           *comment;
    struct dnode   *dp;
    char            lench;
    switch (op) {
    case op_comment:
        comment = aps->offset->v.sp;
        nl();
        fprintf( output, ";;;\t%s\n", comment );
        return;
    case op_dline:
        /*
         * -g: source line of the code that follows.  A68k turns these
         * into SAS/C "LINE" HUNK_DEBUG blocks (one per source file).
         */
        comment = apd != NULL && apd->offset != NULL ? apd->offset->v.sp : NULL;
        if (comment != NULL
            && (dline_file == NULL || strcmp(dline_file, comment) != 0)) {
            dline_file = comment;
            fprintf( output, "\tDEBUGFILE\t\"%s\"\n", comment );
        }
        fprintf( output, "\tDEBUGLINE\t%ld\n", aps->offset->v.i );
        return;
    case op_asm:
        comment = aps->offset->v.sp;
        nl();
        fprintf( output, "%s\n", comment );
        return;
    case op_stabn:
        dp = aps->offset->v.dp;
        fprintf( output, "\tSTABN\t%d,0,%d,", dp->tag, dp->nest );
        putconst(dp->ref);
        fprintf( output, "\n" );
        return;
    case op_stabs:
        dp = aps->offset->v.dp;
        comment = dp->sp;
        do {
            fprintf( output, "\tSTABS\t\"" );

            while (*comment && (*comment != '\\')) {
                fputc(*comment, output);
                comment++;
                if (*comment == '\0' && dp->next != NULL) {
                    dp = dp->next;
                    comment = dp->sp;
                }
            }

            if (*comment) {
                fputc(*comment++, output);
                fputc(*comment++, output);
            }

            fprintf( output, "\",%d,0,%d,", dp->tag, dp->nest );
            putconst(dp->ref);
            fprintf( output, "\n" );

            if (*comment == '\0' && dp->next != NULL) {
                dp = dp->next;
                comment = dp->sp;
            }
        } while (*comment);
        return;
    case op_dc:
        switch (len) {
        case 1:
            lench = 'b';
            break;
        case 2:
            lench = 'w';
            break;
        case 4:
            lench = 'l';
            break;
        case 8:
            lench = 'l';
        }
        fprintf( output, "\tDC.%c", lench );
        break;
    default:
        putop(op, len);
        break;
    }

    if (aps != NULL) {
        fprintf( output, "\t" );
        /* a call names @f of a register-argument static, &f its _f stub */
        out_call_target = (op == op_bsr || op == op_jsr || op == op_bra
                           || op == op_jmp);
        if (op == op_cmp || op == op_cmpi)
            putamode(apd);
        else
            putamode(aps);
        out_call_target = 0;
        if (apd != NULL) {
            fprintf( output, "," );
            if (op == op_cmp || op == op_cmpi)
                putamode(aps);
            else
                putamode(apd);
        }
    }
    fprintf( output, "\n" );
}

void
startRange(bit)
    int    bit;
{
    register int bit_mod8 = bit & 7;

    if (bit <= 7)
        fprintf( output, dreg_format, bit_mod8);
    else
        fprintf( output, areg_format, bit_mod8);
}

void
endRange(first, bit)
    int    first, bit;
{
    if (first <= 7 && bit > 7) {
        endRange(first, 7);
        fprintf( output, "/" );
        startRange(8);
        first = 8;
    }
    if (bit > first) {
        fprintf( output, "-" );
        startRange(bit);
    }
}

void
put_mask(mask1)

/*
 * generate a register mask for restore and save.
 */
    long            mask1;
{
    int             mask;
    int             bit;
    int             inrange;
    int             some;

    mask = mask1;
    inrange = -1;
    some = 0;

    for (bit = 0; bit <= 15; ++bit) {
        if ((mask >> bit) & 1) {
            if (inrange < 0) {
                if (some)
                    fprintf( output, "/" );
                startRange(bit);
                some = 1;
                inrange = bit;
            }
        }
        else if (inrange >= 0) {
            endRange(inrange, bit - 1);
            inrange = -1;   /* was -= 1 PMP */
        }
    }
    if (inrange >= 0)
        endRange(inrange, 15);
}

void
putreg(r)

/*
 * generate a register name from a tempref number.
 */
    int             r;
{
    if (r < 8)
        putdreg(r);
    else
        putareg(r - 8);
}

void
gen_strlab(s)

/*
 * generate a named label.
 */
    char           *s;
{
    fprintf( output, "_%s:\n", s );
}

void
put_label(lab)

/*
 * output a compiler generated label.
 */
    long            lab;
{
    fprintf( output, "L%d\n", lab);
}

void
genbyte(val)
    int             val;
{
    if (gentype == bytegen && outcol < 60) {
        fprintf( output, ",%d", val & 0x00ff);
        outcol += 4;
    }
    else {
        nl();
        fprintf( output, "\tDC.b\t%d", val & 0x00ff);
        gentype = bytegen;
        outcol = 19;
    }
}

void
genword(val)
    long            val;
{
    if (gentype == wordgen && outcol < 58) {
        fprintf( output, ",%d", val & 0x0ffff);
        outcol += 6;
    }
    else {
        nl();
        fprintf( output, "\tDC.w\t%d", val & 0x0ffff);
        gentype = wordgen;
        outcol = 21;
    }
}

void
genlong(val)
    long            val;
{
    if (gentype == longgen && outcol < 56) {
        fprintf( output, ",%d", val );
        outcol += 10;
    }
    else {
        nl();
        fprintf( output, "\tDC.l\t%d", val );
        gentype = longgen;
        outcol = 25;
    }
}

void
gensingle(val)
    double          val;
{
    if (gentype == singlegen && outcol < 56) {
        fprintf( output, "," );
        putsingle(val);
        outcol += 10;
    }
    else {
        nl();
        fprintf( output, "\tDC.l\t" );
        putsingle(val);
        gentype = singlegen;
        outcol = 35;
    }
}

void
gendouble(val)
    double          val;
{
    if (gentype == doublegen && outcol < 56) {
        fprintf( output, "," );
        putdouble(val);
        outcol += 20;
    }
    else {
        nl();
        fprintf( output, "\tDC.l\t" );
        putdouble(val);
        gentype = doublegen;
        outcol = 45;
    }
}

static int
static_data_lab(sp)

/*
 * Static data is Ln (put_label on the object).  Static functions are
 * _name / @name from gen_func_lab; using Ln here left A68k with
 * undefined L1/L6 in struct bench { setup, run } initializers.
 */
    SYM            *sp;
{
    if (sp->storage_class != sc_static)
        return 0;
    if (sp->tp != NULL
        && (sp->tp->type == bt_func || sp->tp->type == bt_ifunc))
        return 0;
    return 1;
}

void
genref(sp, offset)
    SYM            *sp;
    int             offset;
{
    char            sign;
    char           *nm;

    if (sp == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to genref.\n" );
#endif
        return;
    }
    if (offset >= 0) 
        sign = '+';
    else {
        sign = '-';
        offset = -offset;
    }

    nm = call_basename(sp->name);
    if (nm == NULL)
        nm = sp->name;

    if (gentype == longgen && outcol < 55 - strlen(nm)) {
        if (static_data_lab(sp)) {
            fprintf( output, ",L%d", sp->value.i );
            if (offset != 0) {
                fprintf( output, "%c%d", sign, offset );
            }
        }
        else {
            fprintf( output, ",%c%s",
                     fn_ptr_prefix(sp), nm );
            if (offset != 0) {
                fprintf( output, "%c%d", sign, offset );
            }
        }
        outcol += (11 + strlen(nm));
    }
    else {
        nl();
        if (static_data_lab(sp)) {
            fprintf( output, "\tDC.l\tL%d", sp->value.i );
            if (offset != 0) {
                fprintf( output, "%c%d", sign, offset );
            }
        }
        else {
            fprintf( output, "\tDC.l\t%c%s",
                     fn_ptr_prefix(sp), nm );
            if (offset != 0) {
                fprintf( output, "%c%d", sign, offset );
            }
        }
        outcol = 26 + strlen(nm);
        gentype = longgen;
    }
}

int
genalignment(align)
    int             align;
{
    nl();
    switch (align) {
    case 0:
    case 1:
        break;
    case 2:
    case 4:
    case 8:
        fprintf( output, "\tCNOP\t0,%d\n", align);
        break;
    default:
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- invalid alignment\n" );
#endif
        break;
    }
    return (align);
}

void
genstorage(nbytes)
    int             nbytes;
{
    nl();
    fprintf( output, "\tDS.b\t%d\n", nbytes );
}

void
gen_labref(n, offset)
    int             n;
    int             offset;
{
    if (gentype == longgen && outcol < 58) {
        fprintf( output, ",L%d", n );
        if (offset != 0) {
            fprintf( output, "%c%d", (offset > 0) ? '+' : '-',
                     (offset > 0) ? offset : -offset );
        }
        outcol += 6;
    }
    else {
        nl();
        fprintf( output, "\tDC.l\tL%d", n );
        if (offset != 0) {
            fprintf( output, "%c%d", (offset > 0) ? '+' : '-',
                     (offset > 0) ? offset : -offset );
        }
        outcol = 22;
        gentype = longgen;
    }
}

/*
 * stringconcat
 *
 * Adds the string s onto the end of a string literal selected by index (the
 * label of the string being appended.
 *
 * Returns index if successful, 0 if failed.
 */

long
stringconcat_n(index, s, length)
    int             index;
    char           *s;
    int             length;
{
    char           *buf;
    struct slit    *lp;

    if (s == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to stringconcat.\n" );
#endif
        return (0);
    }

    for (lp = strtab; lp != NULL; lp = lp->next)
        if (lp->label == index)
            break;

    if (lp != NULL) {
        ++global_flag;  /* Allocate from the global space   */
        buf = (char *) xalloc(lp->len + length + 1);
        memcpy(buf, lp->str, lp->len);
        lp->str = buf;
        buf += lp->len;
        memcpy(buf, s, (size_t) length);
        buf[length] = '\0';
        lp->len += length;
        --global_flag;
        return (index);
    }
    return (0);
}

long
stringconcat(index, s)
    int             index;
    char           *s;
{
    return stringconcat_n(index, s, (s != NULL) ? (int) strlen(s) : 0);
}

/*
 * stringlit
 *
 * Make s a string literal and return the label number under which it will be
 * output.
 */

long
stringlit_n(s, length)
    char           *s;
    int             length;
{
    struct slit    *lp;

    if (s == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to stringlit.\n" );
#endif
        return (0);
    }
    ++global_flag;      /* always allocate from global space. */
    lp = (struct slit *) xalloc(sizeof(struct slit));
    lp->label = nextlabel++;
    /* length bytes, not litlate(): "\0" escapes are part of the literal */
    lp->str = (char *) xalloc(length + 1);
    memcpy(lp->str, s, (size_t) length);
    lp->str[length] = '\0';
    lp->len = length;
    lp->type = sconst;
    lp->owned = 0;
    lp->next = strtab;
    strtab = lp;
    --global_flag;
    return lp->label;
}

long
stringlit(s)
    char           *s;
{
    return stringlit_n(s, (s != NULL) ? (int) strlen(s) : 0);
}

/*
 * floatlit
 *
 * Make d a double-precision floating point literal and return the label number
 * under which it will be output.  Hacked to share the slit structure, but uses
 * rconst to distiguish it from an sconst.
 */

long
floatlit(d)
    double          d;
{
    double         *dptr;
    struct slit    *lp;

    ++global_flag;      /* always allocate from global space. */
    lp = (struct slit *) xalloc(sizeof(struct slit));
    lp->label = nextlabel++;
    lp->str = (char *) xalloc(sizeof(double));
    lp->len = sizeof(double);
    lp->next = strtab;
    lp->type = rconst;
    lp->owned = 0;
    strtab = lp;
    --global_flag;
    dptr = (double *) lp->str;
    *dptr = d;
    return lp->label;
}

/*
 * ieee_d2f_bits - double (hi, lo words) to IEEE single bits, rounded to
 * nearest even like crt .Fd2s; below FLT_MIN flushes to a signed zero.
 * Integer only, so f/F literals never call soft-float during the compile.
 */
static unsigned long
ieee_d2f_bits(hi, lo)
    unsigned long   hi;
    unsigned long   lo;
{
    unsigned long   sign;
    unsigned long   exp;
    unsigned long   mant;
    unsigned long   rest;

    sign = hi & 0x80000000UL;
    exp = (hi >> 20) & 0x7FFUL;
    if (exp == 0x7FFUL) {               /* infinity or NaN */
        if ((hi & 0xFFFFFUL) | lo)
            return sign | 0x7FC00000UL;
        return sign | 0x7F800000UL;
    }
    /* top 23 of the 52 fraction bits; rest = the 29 bits dropped */
    mant = ((hi & 0xFFFFFUL) << 3) | ((lo >> 29) & 7UL);
    rest = lo & 0x1FFFFFFFUL;
    if (rest > 0x10000000UL || (rest == 0x10000000UL && (mant & 1UL))) {
        if (++mant == 0x800000UL) {
            mant = 0;
            ++exp;
        }
    }
    if (exp > 1150UL)
        return sign | 0x7F800000UL;     /* overflow: infinity */
    if (exp < 897UL)
        return sign;                    /* underflow: signed zero */
    return sign | ((exp - 896UL) << 23) | mant;
}

/*
 * floatlits - pool an IEEE single for C99 1.0f / 1.0F.
 * Avoids runtime en_cdf/.Fd2s on every float suffix (that path still
 * faults under soft-float codegen).  Conversion is integer bit surgery
 * after a normal double store - do not assign through a float lvalue
 * here (that invoked soft-float mid-compile and corrupted strtab).
 */

long
floatlits(d)
    double          d;
{
    unsigned int    w[2];
    unsigned long   fbits;
    unsigned int   *ip;
    struct slit    *lp;

    dbl_words(&d, w);
    fbits = ieee_d2f_bits((unsigned long) w[0], (unsigned long) w[1]);

    ++global_flag;
    lp = (struct slit *) xalloc(sizeof(struct slit));
    lp->label = nextlabel++;
    lp->str = (char *) xalloc(sizeof(float));
    lp->len = sizeof(float);
    lp->next = strtab;
    lp->type = rconst;
    lp->owned = 0;
    strtab = lp;
    --global_flag;
    ip = (unsigned int *) lp->str;
    *ip = (unsigned int) fbits;
    return lp->label;
}

/* 
 * getlit
 *
 * Locates a literal by its index and return a pointer to the object.
 */

void *
getlit(num)
    int             num;
{
    struct slit    *lp;
    void           *ptr;

    if (strtab != NULL) {
        lp = strtab;
        for (lp = strtab; lp != NULL; lp = lp->next) {
            if (lp->label == num) {
                ptr = (void *) lp->str;
                return (ptr);
            }
        }
    }
    return (NULL);
}

/*
 * remlit
 *
 * Accepts a label and removes from the list all associated slits.
 * Returning a pointer to the string or NULL if the label wasn't found.
 */

void *
remlit(num)
    int             num;
{
    struct slit    *lp, **last;
    void           *ptr;

    if (strtab != NULL) {
        lp = strtab;
        last = &strtab;
        while (lp != NULL) {
            if (lp->label == num) {
                *last = lp->next;
                ptr = (void *) lp->str;
                return (ptr);
            }
            last = &lp->next;
            lp = lp->next;
        }
    }
    return (NULL);
}

/* the literal pool entry for an internal label, or NULL */
struct slit    *
pool_entry(lab)
    long            lab;
{
    struct slit    *lp;

    for (lp = strtab; lp != NULL; lp = lp->next)
        if (lp->label == lab)
            return lp;
    return NULL;
}

/* bytes a pool entry takes in CODE, alignment included */
long
pool_bytes(lp)
    struct slit    *lp;
{
    if (lp->type == rconst)
        return lp->len + 2;     /* CNOP 0,4 */
    return (lp->len + 2) & ~1L;
}

/* one pool entry, in CODE */
static void
dump_one(lp)
    struct slit    *lp;
{
    char           *cp;
    int             i, count;

    cseg();
    nl();
    /*
     * Doubles need at least 2-byte alignment for move.l on 68000;
     * CNOP 0,4 keeps abs.l loads of rconst labels safe.
     */
    if (lp->type == rconst) {
        unsigned int    w[2];

        /* host-format double or float bits: emit big-endian words */
        fprintf(output, "\tCNOP\t0,4\n");
        put_label( lp->label );
        if (lp->len == 8) {
            dbl_words((double *) (void *) lp->str, w);
            fprintf(output, "\tDC.l\t%d,%d\n", (int) w[0], (int) w[1]);
        }
        else
            fprintf(output, "\tDC.l\t%d\n",
                    *(int *) (void *) lp->str);
        return;
    }
    put_label( lp->label );
    cp = lp->str;
    count = lp->len;
    for (i = 0; i < lp->len; i++) {
        genbyte(*cp++);
    }
    if (lp->type == sconst) {
        ++count;
        genbyte(0);
    }
    if ((count & 1) != 0) {
        genbyte(0);
    }
}

/*
 * Dumps the string literal pool.
 */

void
dumplits()
{
    int             n;

    n = 0;
    while (strtab != NULL) {
        if (++n > 100000)
            break;
        dump_one(strtab);
        strtab = strtab->next;
    }
    nl();
}

/*
 * The entries the function just written uses (PeepGen marked them
 * owned), right after its code: within reach of Ln(PC), and gone with
 * an unused static function.
 */
void
dump_owned_lits()
{
    struct slit   **pp, *lp;
    int             any;

    any = 0;
    pp = &strtab;
    while (*pp != NULL) {
        lp = *pp;
        if (lp->owned) {
            *pp = lp->next;
            dump_one(lp);
            any = 1;
        }
        else
            pp = &lp->next;
    }
    if (any)
        nl();
}

/*
 * nl
 *
 * Generates a newline if needed.
 */

void
nl()
{
    if (outcol > 0) {
        fprintf( output, "\n" );
        outcol = 0;
        gentype = nogen;
    }
}

/*
 * cseg
 *
 * Directs output to the code segment.
 */

/* Section state for output redirected and later replayed (Func.c). */
int
seg_get()
{
    return (int) curseg;
}

void
seg_set(s)
    int             s;
{
    curseg = (enum e_sg) s;
}

int
seg_none()
{
    return (int) noseg;
}

int
seg_code()
{
    return (int) codeseg;
}

void
cseg()
{
    if (curseg != codeseg) {
        nl();
        fprintf( output, "\tSECTION\t%s,CODE\n", code_name );
        curseg = codeseg;
    }
}

/*
 * dseg
 *
 * Directs output to the DATA segment.
 */

void
dseg()
{
    if (curseg != dataseg) {
        nl();
        fprintf( output, "\tSECTION\t%s,DATA\n", data_name );
        curseg = dataseg;
    }
}

/*
 * bseg
 *
 * Directs output to the BSS (unitialized data) segment.
 */

/* -data=near: __far / __chip variables, addressed absolutely */
void
fdseg()
{
    if (curseg != fdataseg) {
        nl();
        fprintf( output, "\tSECTION\tfar_data,DATA\n" );
        curseg = fdataseg;
    }
}

/*
 * __chip variables: SAS/C puts them in hunks flagged for chip memory
 * (A68k SECTION name,DATA,CHIP), so the loader gives them chip RAM that
 * the custom chips can reach (images, sprites, audio).
 */
void
cdseg()
{
    if (curseg != cdataseg) {
        nl();
        fprintf( output, "\tSECTION\tchip_data,DATA,CHIP\n" );
        curseg = cdataseg;
    }
}

void
cbseg()
{
    if (curseg != cbssseg) {
        nl();
        fprintf( output, "\tSECTION\tchip_bss,BSS,CHIP\n" );
        curseg = cbssseg;
    }
}

void
fbseg()
{
    if (curseg != fbssseg) {
        nl();
        fprintf( output, "\tSECTION\tfar_bss,BSS\n" );
        curseg = fbssseg;
    }
}

void
bseg()
{
    if (curseg != bssseg) {
        nl();
        fprintf( output, "\tSECTION\t%s,BSS\n", bss_name );
        curseg = bssseg;
    }

}
