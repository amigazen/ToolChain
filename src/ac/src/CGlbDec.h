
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
 * $Log:	CGlbDec.h,v $
 * Revision 3.33  90/04/04  02:29:06  lionel
 * *** empty log message ***
 * 
 * Revision 3.32  90/02/03  16:23:03  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/* Cglbdec.h
 * Header file containing global declarations for the entire program
 */

extern FILE    *input, *list, *ac_output;
#define output ac_output


extern struct OptTab {
    int         Optimize;
    int         List;
    int         Quiet;
    int         Annote;
    int         Frame;
    int         Debug;
    int         MulDiv32;
    int         Builtin;
    int         PreComp;
    int         Stack;
    int         CompileOnly;
    int         PreprocessOnly;
    int         OutputFormat;  /* 0=GCC, 1=SASC, 2=Classic */
    int         WarningsAsErrors;
    int         ShowColumn;
    int         Parms;          /* PARMS_STACK / REGISTER / BOTH */
    int         Cpu020;         /* CPU number: 68020+ = muls.l/divs.l code */
    int         CodeFar;        /* SAS/C code=far: jsr, not bsr, in-file */
    int         MathCall;       /* MATH_AUTO / MATH_STUB / MATH_INLINE / MATH_68881 */
    int         DataNear;       /* SAS/C data=near: globals as sym(A4) */
}       Options;

/*
 * Byte offsets into Options.  ac-self collapses Options.member to (Options+0);
 * Cmain must use these so gen-2 still sets Quiet/List/PreComp/CompileOnly correctly.
 */
#define OPT_OFF_Optimize          0
#define OPT_OFF_List              4
#define OPT_OFF_Quiet             8
#define OPT_OFF_Annote           12
#define OPT_OFF_Frame            16
#define OPT_OFF_Debug            20
#define OPT_OFF_MulDiv32         24
#define OPT_OFF_Builtin          28
#define OPT_OFF_PreComp          32
#define OPT_OFF_Stack            36
#define OPT_OFF_CompileOnly      40
#define OPT_OFF_PreprocessOnly   44
#define OPT_OFF_OutputFormat     48
#define OPT_OFF_WarningsAsErrors 52
#define OPT_OFF_ShowColumn       56
#define OPT_OFF_Parms            60
#define OPT_OFF_Cpu020           64
#define OPT_OFF_CodeFar          68
#define OPT_OFF_MathCall         72
#define OPT_OFF_DataNear         76

/*
 * IEEE soft-float operations (GenFloat): call the .FD / .FS helpers in
 * crt/ac_ieee.lib, or call mathieeedoubbas/singbas in place (movem,
 * movea base,A6, jsr -LVO(A6)).  Auto inlines when optimising.
 */
#define MATH_AUTO       0
#define MATH_STUB       1
#define MATH_INLINE     2
#define MATH_68881      3       /* FPU instructions (68020+ with 68881/2, 040, 080) */
#define IEEE_A0         0       /* gen_ieee_call: right operand at (A0) */
#define IEEE_REG        1       /* operands in D0[/D1] */
#define OPT_REF(off) (*(int *) ((char *) &Options + (off)))

extern void default_options(void);
extern int  icon_const_value();
extern void dodecl(int defclass);
extern int  blockdeclbegin(void);
extern int  fordeclbegin(void);
extern void do_static_assert(void);
extern void ungetsym(void);

extern long ival;
extern long ival_hi;
extern int ival_unsigned;
extern int rval_float_suffix;
extern double   rval;
extern int  lineno;
extern int  nextlabel;
extern int  lastch;
extern char lastid[MAX_IDP1];
extern char laststr[MAX_STLP1];
extern int  laststr_len;
extern char    *curfile;
extern long getsym_calls;
extern int lastst;   /* token type; int not enum - SAS/C emits 16-bit enum (DC.w) */
extern struct slit *strtab;

extern TABLE    gsyms, lsyms, labsyms;
extern SYM     *lastfunc;
extern SYM     *lasthead;

extern int  lc_static;
extern int  lc_base;
extern int  lc_auto;
extern int  lc2_auto;
/*
 * Local structs, unions and arrays get frame space from lc_agg, which a
 * block gives back at its end so that sibling blocks share the space.
 * Their offsets are provisional, -(AC_AGG_BIAS + offset + size), until
 * block() (Func.c) moves the whole area below the scalars.  Scalars keep
 * a slot of their own: the register allocator and loop-invariant code
 * motion tell variables apart by their frame offset.
 */
#define AC_AGG_BIAS 0x10000000L
extern int  lc_agg;
extern int  lc_agg_max;
extern int  nest_level;
extern int  maxparmsize;

extern char data_name[64];
extern char code_name[64];
extern char bss_name[64];

extern int  float_auto;

extern struct snode *bodyptr;   /* parse tree for function */
extern struct snode *autohead;
extern struct snode *autotail;

extern struct libcall  *libpragma;
extern struct flibcall *flibpragma;
extern struct syscall  *syspragma;
extern struct tagcall  *tagpragma;
extern struct msgcall  *msgpragma;
 
extern int      global_flag;
extern TABLE    defsyms;
extern TABLE    cmd_defsyms;
extern TABLE    cmd_undefsyms;
extern TABLE    cmd_include;
extern TABLE    cmd_local;

extern int      save_mask;  /* register save mask */
extern int      omit_frame; /* 1 = no link/unlk; params addressed from A7 */
extern int      frame_pseudo;
extern int      volatile_fn;
extern int      union_seen, alias_any;
extern int      volatile_seen;  /* PeepGen keeps no memory value in a register */   /* 1 = A5 is a register variable candidate */
extern int      PdcFlags;
extern int      inline_retlab;
extern struct ac_inline ac_inlines[AC_MAX_INLINE];
extern int      ac_ninline;
extern void     inline_offer();
extern void     inline_expand();
extern struct snode *inline_copy_for_call();
extern struct amode *try_inline_call();
extern struct amode *try_expand_memop();
/* Frame pointer helpers for frameless leaves (GenCode.c). */
extern int      frame_areg(void);
extern long     frame_disp(long off);
extern long     icon_unpoison(long v);
extern int      d16_ok(long v);
extern struct amode *make_frame_ref(long off);

/* Lexer input line reader (not POSIX getline from stdio.h). */
extern int      ac_getline(int listflag);
extern void     pp_tail_getline(int listflag);

/* -g line debug (OutCode.c) */
extern void     dline_reset(void);

/* Default -I paths for Amiga self-host (compinc/ before include/). */
extern void     install_bootstrap_includes(void);

/* Strip __LIBCALL_ / __builtin_ / ... so pragma LVO matches the C name. */
extern char    *call_basename();

/* SAS/C parameters=register / both (RegArgs.c). */
extern int      proto_ellipsis;
extern int      parse_parms_option();
extern int      strip_parms_options();
extern int      parse_cpu_option();
extern int      strip_cpu_options();
extern int      fn_is_main_name();
extern int      fn_type_regargs();
extern int      fn_uses_regargs();
extern int      fn_asm_direct();
extern int      fn_auto_ra();
extern int      fn_ptr_prefix();
extern int      out_call_target;
extern int      fn_has_regparms();
extern int      fn_param_reg();
extern long     fn_param_mask();
extern int      fn_uses_both();
extern int      ra_kind();
extern int      ra_stack_slot();
extern int      ra_assign();
extern int      ra_for_param();
extern int      ra_slot_base();
extern int      ra_pop_from_type();
extern int      ra_count_from_type();
extern TYP      *fn_type_peel();
extern char     asm_name_prefix();
extern void     gen_func_lab();
extern void     gen_regargs_stub();
extern void     gen_regargs_spill();
