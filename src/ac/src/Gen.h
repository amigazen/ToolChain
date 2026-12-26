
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
 * $Log:	Gen.h,v $
 * Revision 3.33  90/04/05  22:50:00  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:23:53  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/* Gen.h
 * Code generation structures and constants
 */

#define F_DREG  1   /* data register direct mode allowed */
#define F_AREG  2   /* address register direct mode allowed */
#define F_MEM   4   /* memory alterable modes allowed */
#define F_IMMED 8   /* immediate mode allowed */
#define F_ALT   7   /* alterable modes */
#define F_DALT  5   /* data alterable modes */
#define F_ALL   15  /* all modes allowed */
#define F_VOL   16  /* need volitile operand */
#define F_NOVALUE 32    /* dont need result value */
#define F_FREG  64  /* Floating Point reg only */

enum e_op {
    op_abcd, op_add, op_adda, op_addi, op_addq, op_addx, op_and, op_andi,
    op_asl, op_asm, op_asr, op_bcc, op_bchg, op_bclr, op_bcs, op_beq,
    op_bge, op_bgt, op_bhi, op_ble, op_bls, op_blt, op_bmi, op_bne,
    op_bpl, op_bra, op_bset, op_bsr, op_btst, op_bvc, op_bvs, op_chk,
    op_clr, op_cmp, op_cmpa, op_cmpi, op_cmpm, op_comment, op_dbcc, op_dbcs,
    op_dbeq, op_dbf, op_dbge, op_dbgt, op_dbhi, op_dble, op_dbls, op_dbmi,
    op_dbne, op_dbpl, op_dbra, op_dbt, op_dbvc, op_dbvs, op_dc, op_divs,
    op_divu, op_eor, op_eori, op_exg, op_ext, op_fadd, op_fdiv, op_fmod,
    op_fmove, op_fmul, op_fneg, op_fsub, op_jmp, op_jsr, op_label, op_lea,
    op_link, op_lsl, op_lsr, op_mods, op_modu, op_move, op_movea, op_movem,
    op_movep, op_moveq, op_muls, op_mulu, op_nbcd, op_neg, op_negx, op_nop,
    op_not, op_or, op_ori, op_pea, op_reset, op_rol, op_ror, op_roxl,
    op_roxr, op_rte, op_rtr, op_rts, op_sbcd, op_scc, op_scs, op_seq,
    op_sf, op_sge, op_sgt, op_shi, op_sle, op_sls, op_slt, op_smi,
    op_sne, op_spl, op_st, op_stabn, op_stabs, op_dline, op_stop, op_sub, op_suba,
    op_subi, op_subq, op_subx, op_svc, op_svs, op_swap, op_tas, op_trap,
    op_trapv, op_tst, op_unlk,
    /* Append only.  68020+: divsl.l/divul.l <ea>,Dr:Dq (32/32, remainder) */
    op_divsl, op_divul,
    /* 68020+: mulsl.l/mulul.l <ea>,Dh:Dl (32x32 -> 64), printed muls/mulu */
    op_mulsl, op_mulul,
    /* 68020+: extb.l Dn (byte to long) */
    op_extb,
    /*
     * 68881/68882 (-math=68881).  Printed f<op> with a FP_* length:
     * FP_L .l, FP_S .s, FP_D .d.  Only FP0/FP1 are used (scratch).
     * op_fpmove .. op_fpintrz take <ea>,FPn / FPn,<ea>; the FBcc take a
     * label and the FScc a data register, as the 68000 Bcc/Scc do.
     */
    op_fpmove, op_fpadd, op_fpsub, op_fpmul, op_fpdiv, op_fpcmp,
    op_fpneg, op_fpintrz,
    op_fbeq, op_fbne, op_fbogt, op_fboge, op_fbolt, op_fbole,
    op_fbugt, op_fbuge, op_fbult, op_fbule,
    op_fseq, op_fsne, op_fsogt, op_fsoge, op_fsolt, op_fsole
};

#define FP_L    4       /* FPU operand sizes (gen_code length) */
#define FP_S    5
#define FP_D    8
#define FP_X    10      /* .x: FPm,FPn register moves only */
#define is_fpu_op(op)   ((int) (op) >= (int) op_fpmove)
#define is_fpu_bcc(op)  ((int) (op) >= (int) op_fbeq && (int) (op) <= (int) op_fbule)

/*
 * Frame register placeholder (GenStmt frame_pseudo): printed as A16, which
 * no assembler takes, if PeepGen ever left one.  8 and 9 mean PC.
 */
#define AREG_FRAME      16

enum e_am {
    am_dreg, am_areg, am_ind, am_ainc, am_adec, am_indx, am_indx2,
    am_xpc, am_direct, am_immed, am_mask, am_none, am_indx3, am_freg,
    am_pair,    /* Dr:Dq for divsl.l/divul.l: preg = Dr, sreg = Dq */
    am_fpreg    /* 68881 FPn: preg = n */
};

struct libcall {
    struct libcall  *next;
    char            *basename;
    char            *funcname;
    char            *args;
    char            *offset;
};

/* SAS/C pragma structures */
struct flibcall {
    struct flibcall *next;
    char            *basename;
    char            *funcname;
    char            *args;
    char            *offset;
};

struct syscall {
    struct syscall  *next;
    char            *basename;
    char            *funcname;
    char            *args;
    char            *offset;
};

struct tagcall {
    struct tagcall  *next;
    char            *basename;
    char            *funcname;
    char            *args;
    char            *offset;
};

/*
 * Fixed 68000 layout for the five-pointer pragma records above.
 * Self-host may collapse C member offsets to 0; always access via these.
 * On LP64 hosts use native pointer spacing so Mac/Linux AC can parse NDK
 * `#pragma libcall` / `syscall` / `tagcall` without corrupting the record.
 */
#if defined(AC_HOST_POSIX)
#define SZ_LIBCALL       (5 * (int) sizeof(void *))
#define LIBCALL_NEXT(p)  (*(void **) ((char *)(p) + 0 * sizeof(void *)))
#define LIBCALL_BASE(p)  (*(char **) ((char *)(p) + 1 * sizeof(void *)))
#define LIBCALL_FUNC(p)  (*(char **) ((char *)(p) + 2 * sizeof(void *)))
#define LIBCALL_ARGS(p)  (*(char **) ((char *)(p) + 3 * sizeof(void *)))
#define LIBCALL_OFF(p)   (*(char **) ((char *)(p) + 4 * sizeof(void *)))
#else
#define SZ_LIBCALL       20
#define LIBCALL_NEXT(p)  (*(void **) ((char *)(p) + 0))
#define LIBCALL_BASE(p)  (*(char **) ((char *)(p) + 4))
#define LIBCALL_FUNC(p)  (*(char **) ((char *)(p) + 8))
#define LIBCALL_ARGS(p)  (*(char **) ((char *)(p) + 12))
#define LIBCALL_OFF(p)   (*(char **) ((char *)(p) + 16))
#endif

struct msgcall {
    struct msgcall  *next;
    int             msg_num;
    int             msg_state;  /* 0=error, 1=warning, 2=ignore */
    int             push_flag;  /* 1 if push was specified */
};

/* addressing mode structure       */

struct amode {
    enum e_am       mode;
    enum e_am       preg;
    enum e_am       sreg;
    char        tempflag;
    char        signedflag;
    char        scale;  /* am_indx2/3: index * (1 << scale), 68020 */
    int         deep;   /* stack depth on allocation */
    struct enode   *offset;
};

/* output code structure   */

struct ocode {
    struct ocode   *fwd, *back;
    enum e_op       opcode;
    short       length;
    struct amode   *oper1, *oper2;
    unsigned long   live;   /* Flow.c: registers read later */
    short           livef;  /* and condition codes */
};
