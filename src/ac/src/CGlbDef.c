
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
 * $Log:	CGlbDef.c,v $
 * Revision 3.33  90/04/04  02:30:03  lionel
 * *** empty log message ***
 * 
 * Revision 3.32  90/02/03  16:23:06  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * CGlbDef.c global definitions
 */

#include    <stdio.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"

FILE *input = NULL;
FILE *list = NULL;
/*
 * Named ac_output (not "output") so the symbol is not _output.
 */
FILE *ac_output = NULL;

/*
 * Struct and Options in one declaration (no separate "struct OptTab Options;").
 * No member assignments here - ac-self fails on Options.field in this file.
 * Defaults applied in default_options() in Cmain.c (has Cglbdec.h).
 */
struct OptTab {
    int             Optimize;
    int             List;
    int             Quiet;
    int             Annote;
    int             Frame;
    int             Debug;
    int             MulDiv32;
    int             Builtin;
    int             PreComp;
    int             Stack;
    int             CompileOnly;
    int             PreprocessOnly;
    int             OutputFormat;  /* 0=GCC, 1=SASC, 2=PDC */
    int             WarningsAsErrors;
    int             ShowColumn;
    int             Parms;
    int             Cpu020;
    int             CodeFar;
    int             MathCall;
    int             DataNear;
} Options;

int             lineno = 0;
int             nextlabel = 0;
int             lastch = 0;
long            getsym_calls = 0;  /* every getsym(); compile() uses it to detect no progress */
int             lastst = (int) id; /* int: A68k link needs DC.l; enum is DC.w + leaks into lastid */
char            lastid[MAX_IDP1] = "";
char            laststr[MAX_STLP1] = "";
/* bytes in laststr for an sconst: "\0" escapes make strlen too short */
int             laststr_len = 0;
char           *curfile;
long            ival = 0;
long            ival_hi = 0;   /* high 32 bits of integer constant (LL/ULL) */
int             ival_unsigned = 0;  /* set by getnumber for U/u integer suffixes */
int             rval_float_suffix = 0; /* 0=double, 1=float (f/F), 2=long double (l/L) */
double          rval;

TABLE           gsyms = {NULL, NULL},
                lsyms = {NULL, NULL},
                labsyms = {NULL, NULL};  /* goto labels: own name space (C89 6.1.2.3) */

SYM            *lastfunc = NULL;
SYM            *lasthead = NULL;
struct slit    *strtab = NULL;

int             lc_static = 0;
int             lc_auto = 0;
int             lc2_auto = 0;
int             lc_agg = 0;
int             lc_agg_max = 0;
int             lc_base = 0;
int             float_auto = 0;
int             nest_level = 0;
int             maxparmsize = 0;

char            code_name[ 64 ] = "1";
char            data_name[ 64 ] = "2";
char            bss_name[ 64 ] = "3";

struct snode   *bodyptr = NULL;
struct snode   *autohead = NULL;
struct snode   *autotail = NULL;

struct libcall *libpragma = NULL;
struct flibcall *flibpragma = NULL;
struct syscall *syspragma = NULL;
struct tagcall *tagpragma = NULL;
struct msgcall *msgpragma = NULL;

int             global_flag = 1;
TABLE           defsyms = {NULL, NULL};
TABLE           cmd_defsyms = {NULL, NULL};
TABLE           cmd_undefsyms = {NULL, NULL};
TABLE           cmd_include = {NULL, NULL};
TABLE           cmd_local = {NULL, NULL};

int             save_mask = 0;  /* register save mask    */
int             omit_frame = 0; /* SAS/C-style frameless leaf (params via A7) */
int             frame_pseudo = 0;
int             volatile_fn = 0;    /* ... in the function being compiled */
int             union_seen = 0;     /* a union of 4 bytes or more was used */
int             alias_any = 0;      /* -alias: types say nothing of overlap */
int             volatile_seen = 0;  /* a volatile object was read or written */   /* frame refs use A8 until PeepGen picks A7 or A5 */
int             PdcFlags = 0;   /* Flags to load libraries   */
int             inline_retlab = -1;
struct ac_inline ac_inlines[AC_MAX_INLINE];
int             ac_ninline = 0;

