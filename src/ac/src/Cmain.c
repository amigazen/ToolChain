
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
 * $Log:	Cmain.c,v $
 * Revision 3.33  90/04/04  02:23:36  lionel
 * Added command line support for stack checking.
 * 
 * Revision 3.32  90/02/03  16:23:09  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Cmain.c
 * 
 * This is the main entry point to the compiler.  It manages compile-time
 * options and the individual steps that are performed during a compilation.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "host_posix.h"
#if defined(AC_HOST_POSIX)
#include    <unistd.h>
#endif
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"
#include    "Version.h"
#include    "FrontEnd.h"
#include    "ErrRexx.h"
extern int      warn_implicit;  /* GetSym.c */
extern int      fpu_strict;     /* GenFloat.c: -fpstrict */
extern void     pp_dump(FILE *);  /* GetSym.c: -E */

/*
 * Crash / CLI breadcrumbs for Amiga self-host (ac-self / ac-self2).
 * Uses dos.library Output()+Write only - no printf/stdio.
 * Default OFF - the strings and Write() calls cost several KB in Cmain.
 * Enable with -DAC_DEBUG=1 when chasing self-host hangs.
 */
#if !defined(AC_DEBUG)
#define AC_DEBUG 0
#endif

#if AC_DEBUG && !defined(AC_HOST_POSIX)
long Output();
long Write();
int fflush();

/*
 * Raw Write(Output()) bypasses the cclib FILE buffer.  Flush first so a
 * mid-line fprintf (e.g. MemMgt "bytes local tables") is not split by
 * an acdbg line when the 1024-byte stdio buffer fills under redirect.
 */
static void
ac_dbg(msg)
char *msg;
{
	long n;
	long out;

	if (msg == 0)
		return;
	if (stdout != 0)
		fflush(stdout);
	n = 0;
	while (msg[n] != '\0')
		n++;
	out = Output();
	if (out != 0)
		Write(out, msg, n);
}

static void
ac_dbg_long(prefix, v)
char *prefix;
long v;
{
	char buf[12];
	char *p;
	unsigned long u;
	int neg;

	ac_dbg(prefix);
	neg = 0;
	if (v < 0) {
		neg = 1;
		u = (unsigned long)(-v);
	} else
		u = (unsigned long)v;
	p = &buf[11];
	*p = '\0';
	if (u == 0)
		*--p = '0';
	else {
		while (u != 0) {
			*--p = (char)('0' + (int)(u % 10));
			u = u / 10;
		}
	}
	if (neg)
		*--p = '-';
	ac_dbg(p);
	ac_dbg("\n");
}

static void
ac_dbg_s(prefix, s)
char *prefix;
char *s;
{
	ac_dbg(prefix);
	if (s == 0)
		ac_dbg("(null)");
	else
		ac_dbg(s);
	ac_dbg("\n");
}

static void
ac_dbg_opt(c, arg)
int c;
char *arg;
{
	char ch[2];

	ac_dbg("acdbg: getopt '");
	ch[0] = (char)c;
	ch[1] = '\0';
	ac_dbg(ch);
	ac_dbg("'\n");
	if (arg != 0)
		ac_dbg_s("acdbg:   optarg=", arg);
}
#else
#define ac_dbg(msg)		((void)0)
#define ac_dbg_long(p, v)	((void)0)
#define ac_dbg_s(p, s)		((void)0)
#define ac_dbg_opt(c, a)	((void)0)
#endif

char *HelpMsg[] = {
    VERSION,
    " by amigazen project\n",
    "Based upon prior work by Paul Petersen, Lionel Hummel, Matthew Brandt and Jeff Lydiatt.\n\n",
    "Usage: AC [options] file...\n\n",
    "\t-c\t\tCompile source files without linking\n",
    "\t-D name[=value]\tDefine a preprocessor symbol\n",
    "\t-E\t\tPreprocess only; do not compile, assemble or link\n",
    "\t-g\t\tGenerate debugging information\n",
    "\t-I directory\tAdd directory to include search path\n",
    "\t-L directory\t(Not Implemented) Add directory to library search path\n",
    "\t-o outfile\tSpecify output file name\n",
    "\t-O\t\tOptimize code (default: ON, use -n to turn off)\n",
    "\t-s\t\t(Not Implemented) Strip symbol information from output\n",
    "\t-U name\t\tUndefine a preprocessor symbol\n\n",
    "AC-Specific Options:\n",
    "\t-a\t\tAnnotate the assembler listing with source\n",
    "\t-b\t\tGenerate inline assembler for builtins\n",
    "\t-f reg\t\tUse address register [4|5|6] as the frame pointer\n",
    "\t-f gcc|sasc|pdc\tSelect error output format\n",
    "\t-l\t\tCreate a source listing file\n",
    "\tLINK\t\tAssemble with A68k and link with ALink after\n"
    "\t\t\tcompiling; -o names the program (also -link)\n",
    "\tCCLIB\t\tUse the cclib.library runtime, not ac.lib;\n"
    "\t\t\tdefines __CCLIB__ (also -cclib)\n",
    "\terrorrexx\tSend diagnostics to the acmsg message browser, as\n"
    "\t\t\tSAS/C ERRORREXX (AmigaOS build; also -errorrexx,\n"
    "\t\t\terrrexx; noerrorrexx turns it off)\n",
    "\t-n\t\tTurn off optimization\n",
    "\t-p [0|file]\tCreate or use precompiled header\n",
    "\t-q\t\tRun quietly\n",
    "\t-r\t\tUse library for integer math\n",
    "\t-rr\t\tparameters=register (SAS/C @name / D0 D1 A0 A1)\n",
    "\t-rb\t\tparameters=both (_name stub + @name)\n",
    "\t-rs\t\tparameters=stack (default)\n",
    "\t-parms=mode\tstack, register, or both (also parameters=)\n",
    "\t-S\t\tEnable stack checking\n",
    "\t-cpu=680x0\t68000 (default), 68010, 68020, 68030 or 68040;\n"
    "\t\t\t68020+ use muls.l/divs.l (also cpu=, -m680x0)\n",
    "\t-code=far\tCall functions with jsr, not bsr (SAS/C code=far;\n"
    "\t\t\tdefault near: bsr, the linker adds ALVs)\n",
    "\t-data=near\tGlobal data in __MERGED as sym(A4); __saveds\n"
    "\t\t\tfunctions load A4 (SAS/C data=near; default far)\n",
    "\t-math=inline\tCall the IEEE math libraries in place for float\n"
    "\t\t\toperations (default when optimizing)\n",
    "\t-math=stub\tCall the smaller .FD/.FS helpers instead\n"
    "\t-math=68881\tUse FPU instructions (68881/68882, 68040, 68080);\n"
    "\t\t\timplies -cpu=68020 (also -m68881).  Like SAS/C, results\n"
    "\t\t\tstay in FPU registers at FPU precision within an expression\n"
    "\t-fpstrict\tWith -math=68881: round every double result to double\n",
    "\t-alias\t\tPointers to different types may point to the same object\n"
    "\t\t\t(also -fno-strict-aliasing)\n",
    "\t-defer=KB\tMemory for holding functions back so functions\n"
    "\t\t\tdefined later can be inlined (default 128, 0 off)\n",
    "\t-W error\t\tTreat warnings as errors\n",
    "\t-W no-error\t\tDon't treat warnings as errors\n",
    "\t-W column\t\tShow column numbers in error messages\n",
    "\t-W no-column\t\tDon't show column numbers in error messages\n",
    "\t-W commentnest\tEnable SAS/C nested block comments\n",
    "\t-Wno-implicit-function-declaration\n\t\t\tNo warning for calls to undeclared functions\n",
    "\t-?\t\tThis help information\n",
    NULL
};



char            infile[AC_PATHMAX], listfile[AC_PATHMAX], outfile[AC_PATHMAX],
                prefile[AC_PATHMAX];
char           *progname;
int             mainflag;
extern TABLE    tagtable;
extern int      total_errors;
extern int      inclnum;
extern int      fatal;
extern char    *incldir[];
extern char    *prepbuffer;
extern char    *itoa();
extern char    *litlate();
extern char    *xalloc();
extern void     read_precomp(), dump_precomp(), fmt_precomp();
extern void     pp_alloc_buffers();
extern int      comment_nesting;

void  usage(), makename(), summary(), closefiles();
extern int      link_mode;
extern int      link_input(), link_add_asm(), link_run();
extern void     link_set_output(), link_default_output();

/*
 * Copy a file name into one of the AC_PATHMAX buffers, leaving room for
 * the extension makename() may put on it (.lis, .pre, .prc, .s).
 */
void
set_path(char *dst, char *src)
{
    if (strlen(src) + 5 >= (size_t) AC_PATHMAX) {
        fprintf(AC_DIAG_STREAM, "ac: file name too long (max %d): %s\n",
                AC_PATHMAX - 6, src);
        exit(AC_FAIL);
    }
    strcpy(dst, src);
}

#if !defined(AC_HOST_POSIX)
/*
 * SAS/C startup (c.o) gives main a stack of at least __stack bytes.  The
 * shell default (4K) overflows on large sources such as Mbed TLS's
 * psa_crypto.c: recursive-descent parsing of deep macro expansions.
 */
#ifdef __SASC
/* c.o reads it A4-relative: keep it near under DATA=FAR (slink Error 510) */
long __near     __stack = 262144L;
#else
long            __stack = 262144L;
#endif
#endif

/*
 * @file response files (as gcc/clang): each "@name" argument is replaced
 * by the arguments read from that file, split on white space; "..." keeps
 * spaces in one argument and a line starting with # is a comment.  The
 * AmigaDOS shell line is ~512 bytes, too short for Mbed TLS's 20 -I paths
 * (ports/mbedtls/build-amiga uses @ACDIR:ports/mbedtls/amiga.opts).
 * The new argv and its strings are malloc'd and live for the whole run.
 */
static char *
rsp_word(FILE *fp)
{
    char            buf[1024];
    char           *s;
    int             c, n, quote;

    for (;;) {
        c = getc(fp);
        while (c == ' ' || c == '\t' || c == '\n' || c == '\r')
            c = getc(fp);
        if (c != '#')
            break;
        while (c != EOF && c != '\n')
            c = getc(fp);
    }
    if (c == EOF)
        return NULL;
    n = 0;
    quote = 0;
    while (c != EOF && (quote || (c != ' ' && c != '\t' && c != '\n' && c != '\r'))) {
        if (c == '"')
            quote = !quote;
        else if (n < (int) sizeof(buf) - 1)
            buf[n++] = (char) c;
        c = getc(fp);
    }
    buf[n] = '\0';
    s = (char *) malloc((size_t) n + 1);
    if (s != NULL)
        strcpy(s, buf);
    return s;
}

static int
expand_response_files(int argc, char ***pargv)
{
    char          **argv, **nv, **t;
    char           *w;
    FILE           *fp;
    int             i, n, cap;

    argv = *pargv;
    for (i = 1; i < argc; i++)
        if (argv[i][0] == '@')
            break;
    if (i == argc)
        return argc;
    cap = argc + 64;
    nv = (char **) malloc(sizeof(char *) * (size_t) cap);
    if (nv == NULL)
        return argc;
    n = 0;
    for (i = 0; i < argc; i++) {
        if (i == 0 || argv[i][0] != '@') {
            nv[n++] = argv[i];
        }
        else if ((fp = fopen(argv[i] + 1, "r")) == NULL) {
            fprintf(stderr, "%s: can't open response file %s\n", argv[0], argv[i] + 1);
            exit(20);
        }
        else {
            while ((w = rsp_word(fp)) != NULL) {
                if (n + 1 >= cap) {
                    cap *= 2;
                    t = (char **) realloc((char *) nv, sizeof(char *) * (size_t) cap);
                    if (t == NULL)
                        break;
                    nv = t;
                }
                nv[n++] = w;
            }
            fclose(fp);
        }
        if (n + 1 >= cap) {
            cap *= 2;
            t = (char **) realloc((char *) nv, sizeof(char *) * (size_t) cap);
            if (t == NULL)
                break;
            nv = t;
        }
    }
    nv[n] = NULL;
    *pargv = nv;
    return n;
}

extern char    *palloc();
extern char    *pstrdup();

void
add_option(TABLE *tbl, char *cmd)
{
    char    *ptr;
    SYM     *sp;

    sp = (SYM *) palloc(SZ_SYM);      /* lives for every unit */
    sp->storage_class = sc_define;
    sp->storage_type = sc_define;
    sp->value.s = NULL;
    sp->tp = NULL;

    for (ptr = cmd; *ptr; ++ptr) 
        if (*ptr == '=')
            break;
    
    if (*ptr == '=') 
        *ptr++ = '\0';

    sp->name = pstrdup(cmd);

    if (*ptr)
        sp->value.s = pstrdup(ptr);

    if (tbl->head == NULL) 
        tbl->head = tbl->tail = sp;
    else {
        tbl->tail->next = sp;
        while (tbl->tail->next != NULL)
            tbl->tail = tbl->tail->next;
    }
}

/* Case-insensitive string equality, for SAS/C option keywords. */
static int
opt_streq_ci(a, b)
    char           *a;
    char           *b;
{
    int             ca, cb;

    for (;;) {
        ca = (unsigned char) *a++;
        cb = (unsigned char) *b++;
        if (ca >= 'A' && ca <= 'Z')
            ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z')
            cb += 'a' - 'A';
        if (ca != cb)
            return 0;
        if (ca == '\0')
            return 1;
    }
}

/*
 * CPU and code model.  Options.Cpu020 holds the CPU number (68000 ... 68040);
 * 68020 and up get 32-bit muls.l/divs.l/divsl.l code.  Accepted forms:
 *   -cpu=N  -mcpu=N  -mN  (N = 68000 68010 68020 68030 68040)
 *   cpu=N  CPU=N         (SAS/C option spelling)
 */
int
parse_cpu_option(arg)
    char           *arg;
{
    char           *p;
    long            n;

    if (arg == NULL)
        return 0;
    p = arg;
    if (*p == '-')
        ++p;
    /* SAS/C CODE=NEAR|FAR: calls to functions in this file use bsr / jsr */
    if (strcmp(p, "code=near") == 0 || strcmp(p, "CODE=NEAR") == 0) {
        OPT_REF(OPT_OFF_CodeFar) = 0;
        return 1;
    }
    if (strcmp(p, "code=far") == 0 || strcmp(p, "CODE=FAR") == 0) {
        OPT_REF(OPT_OFF_CodeFar) = 1;
        return 1;
    }
    /*
     * SAS/C DATA=NEAR|FAR: global and static data in the __MERGED
     * section, addressed as sym(A4) from _LinkerDB (__saveds loads A4)
     */
    if (strcmp(p, "data=near") == 0 || strcmp(p, "DATA=NEAR") == 0) {
        OPT_REF(OPT_OFF_DataNear) = 1;
        return 1;
    }
    if (strcmp(p, "data=far") == 0 || strcmp(p, "DATA=FAR") == 0) {
        OPT_REF(OPT_OFF_DataNear) = 0;
        return 1;
    }
    /*
     * SAS/C ERRORREXX / NOERRORREXX (shortest spelling errrexx): send the
     * diagnostics to the acmsg message browser, for editors and IDEs.
     * Accepted by every build so that one option list serves all; only
     * the AmigaOS build acts on it (ErrRexx.c), the host ignores it.
     */
    /*
     * CCLIB: the cclib.library runtime instead of ac.lib.  Defines
     * __CCLIB__, which the standard headers test, and links with
     * AC:lib/cc.o and cclib.lib.
     */
    if (opt_streq_ci(p, "cclib")) {
        extern int      link_cclib;

        link_cclib = 1;
        fe_add_define("__CCLIB__");
        return 1;
    }
    /* LINK (SAS/C sc LINK): assemble and link after compiling */
    if (opt_streq_ci(p, "link")) {
        extern int      link_mode;

        link_mode = 1;
        return 1;
    }
    if (opt_streq_ci(p, "errorrexx") || opt_streq_ci(p, "errrexx")) {
        errrexx_set(1);
        return 1;
    }
    if (opt_streq_ci(p, "noerrorrexx") || opt_streq_ci(p, "noerrrexx")) {
        errrexx_set(0);
        return 1;
    }
    /*
     * -defer=KB: memory for functions held back so that functions
     * defined later in the file can be inlined into them (0: off)
     */
    if (strncmp(p, "defer=", 6) == 0 || strncmp(p, "DEFER=", 6) == 0) {
        extern long     fdefer_budget;
        long            kb;

        kb = 0;
        for (p += 6; *p >= '0' && *p <= '9'; p++)
            kb = kb * 10 + (*p - '0');
        fdefer_budget = kb * 1024L;
        return 1;
    }
    /* soft-float operations: helper calls or library calls in place */
    if (strcmp(p, "math=stub") == 0 || strcmp(p, "MATH=STUB") == 0) {
        OPT_REF(OPT_OFF_MathCall) = MATH_STUB;
        return 1;
    }
    if (strcmp(p, "math=inline") == 0 || strcmp(p, "MATH=INLINE") == 0) {
        OPT_REF(OPT_OFF_MathCall) = MATH_INLINE;
        return 1;
    }
    /* FPU code (SAS/C math=68881; gcc -m68881): needs a 68020 or later */
    if (strcmp(p, "math=68881") == 0 || strcmp(p, "MATH=68881") == 0
        || strcmp(p, "math=68882") == 0 || strcmp(p, "MATH=68882") == 0
        || (arg[0] == '-' && strcmp(p, "m68881") == 0)) {
        OPT_REF(OPT_OFF_MathCall) = MATH_68881;
        return 1;
    }
    /* -math=68881 without excess precision: every double result rounded */
    if (strcmp(p, "fpstrict") == 0 || strcmp(p, "FPSTRICT") == 0) {
        fpu_strict = 1;
        return 1;
    }
    /* pointers to different types may point to the same object (SAS/C) */
    if (strcmp(p, "alias") == 0 || strcmp(p, "ALIAS") == 0
        || strcmp(p, "fno-strict-aliasing") == 0) {
        alias_any = 1;
        return 1;
    }
    if (strncmp(p, "cpu=", 4) == 0 || strncmp(p, "CPU=", 4) == 0)
        p += 4;
    else if (strncmp(p, "mcpu=", 5) == 0)
        p += 5;
    else if (arg[0] == '-' && p[0] == 'm' && p[1] == '6')
        p += 1;
    else
        return 0;
    n = 0;
    while (*p >= '0' && *p <= '9')
        n = n * 10 + (*p++ - '0');
    if (*p != '\0')
        return 0;
    switch (n) {
    case 68000:
    case 68010:
    case 68020:
    case 68030:
    case 68040:
        OPT_REF(OPT_OFF_Cpu020) = (int) n;
        return 1;
    default:
        break;
    }
    return 0;
}

int
strip_cpu_options(argc, argv)
    int             argc;
    char          **argv;
{
    int             i;
    int             j;

    if (argv == NULL)
        return argc;
    j = 1;
    for (i = 1; i < argc; i++) {
        if (parse_cpu_option(argv[i]))
            continue;
        argv[j] = argv[i];
        j++;
    }
    if (j < argc)
        argv[j] = NULL;
    return j;
}

void
default_options(void)
{
    /* OPT_REF only - named Options.field collapses to offset 0 under ac-self. */
    OPT_REF(OPT_OFF_Optimize) = 1;
    OPT_REF(OPT_OFF_Frame) = 5;
    OPT_REF(OPT_OFF_ShowColumn) = 1;
}

int
main(int argc, char **argv)
{
    extern char     optsign;
    extern int      optind;
    extern int      opterr;
    extern char    *optarg;
    /* Static: ac-self aliased used_stdin with loop index i in one register. */
    static int      used_stdin;
    int             i, c, files_processed;
    int             argc0;

    ac_dbg("acdbg: main enter\n");
    ac_dbg_long("acdbg: argc=", (long)argc);
    if (argv == 0) {
        ac_dbg("acdbg: argv is NULL - abort\n");
        exit(AC_FAIL);
    }
    for (i = 0; i < argc; i++) {
        ac_dbg_long("acdbg: argv#", (long)i);
        ac_dbg_s("acdbg:   =", argv[i]);
    }

    pp_alloc_buffers();
    opterr = 1;
    used_stdin = FALSE;
    progname = argv[0];
    ac_dbg_s("acdbg: progname=", progname);

    /* Basename "cc" -> POSIX/gcc options + diagnostics; else PDC ac. */
    frontend_set_from_argv0(argv[0]);

    ac_dbg("acdbg: default_options\n");
    default_options();
    if (frontend_mode == FE_CC) {
        /* Force gcc diagnostic shape; skip PDC version banner. */
        OPT_REF(OPT_OFF_OutputFormat) = 0;
    }

#ifdef AC_HOST_POSIX
    open_stdio();
#endif

    argc = expand_response_files(argc, &argv);
    argc = strip_parms_options(argc, argv);
    argc = strip_cpu_options(argc, argv);
    argc0 = argc;
    if (frontend_mode == FE_CC) {
        ac_dbg("acdbg: parse_cc begin\n");
        optind = parse_cc_args(argc0, argv);
        ac_dbg("acdbg: parse_cc done\n");
    } else {
    ac_dbg("acdbg: getopt begin\n");
    while ((c = getopt(argc0, argv, "ABGNQRSabglnqrsd:D:F:f:I:L:o:P:p:u:U:cEW:?")) != EOF) {
        ac_dbg_opt(c, optarg);
        switch (c) {
        case 'a':
        case 'A':
            OPT_REF(OPT_OFF_Annote) = !OPT_REF(OPT_OFF_Annote);
            break;
        case 'b':
        case 'B':
            OPT_REF(OPT_OFF_Builtin) = !OPT_REF(OPT_OFF_Builtin);
            break;
        case 'd':
        case 'D':   /* Define a preprocessor Symbol */
            fe_add_define(optarg);
            break;
        case 'u':
        case 'U':   /* Undefine a preprocessor Symbol */    
            fe_add_undef(optarg);
            break;
        case 'g':
        case 'G':
            OPT_REF(OPT_OFF_Debug) = !OPT_REF(OPT_OFF_Debug);
            break;
        case 'I':   /* Preprocessor include directory */
            fe_add_idir(optarg);
            ac_dbg_s("acdbg: include=", optarg);
            break;
        case 'l':
            OPT_REF(OPT_OFF_List) = !OPT_REF(OPT_OFF_List);
            break;
        case 'n':
        case 'N':
            OPT_REF(OPT_OFF_Optimize) = !OPT_REF(OPT_OFF_Optimize);
            break;
        case 'o':
        case 'O':
            set_path(outfile, optarg);
            ac_dbg_s("acdbg: outfile=", outfile);
            break;
        case 'p':
        case 'P':
            OPT_REF(OPT_OFF_PreComp) = 1;
            if (strcmp(optarg, "0") != 0) {
                OPT_REF(OPT_OFF_PreComp) = 2;
                set_path(prefile, optarg);
            }
            break;
        case 'q':
        case 'Q':
            OPT_REF(OPT_OFF_Quiet) = !OPT_REF(OPT_OFF_Quiet);
            break;
        case 'r':
        case 'R':
            OPT_REF(OPT_OFF_MulDiv32) = !OPT_REF(OPT_OFF_MulDiv32);
            break;
        case 's':
        case 'S':
            OPT_REF(OPT_OFF_Stack) = !OPT_REF(OPT_OFF_Stack);
            break;
        case 'f':
        case 'F':
            /* Check if it's a format option first */
            if (strcmp(optarg, "gcc") == 0) {
                OPT_REF(OPT_OFF_OutputFormat) = 0;
            } else if (strcmp(optarg, "sasc") == 0) {
                OPT_REF(OPT_OFF_OutputFormat) = 1;
            } else if (strcmp(optarg, "pdc") == 0) {
                OPT_REF(OPT_OFF_OutputFormat) = 2;
            } else {
                /* Otherwise treat as frame pointer option */
                i = atoi(optarg);
                if (i >= 4 || i >= 6)
                    OPT_REF(OPT_OFF_Frame) = i;
            }
            break;
        case 'c':
            OPT_REF(OPT_OFF_CompileOnly) = 1;
            ac_dbg("acdbg: CompileOnly\n");
            break;
        case 'E':
            OPT_REF(OPT_OFF_PreprocessOnly) = 1;
            break;
        case 'L':
            /* Library directory - not implemented yet */
            fprintf(AC_DIAG_STREAM, "%s: -L option not implemented\n", progname);
            break;
        case 'W':
            /* Warning options */
            if (strcmp(optarg, "error") == 0) {
                OPT_REF(OPT_OFF_WarningsAsErrors) = 1;
            } else if (strcmp(optarg, "no-error") == 0) {
                OPT_REF(OPT_OFF_WarningsAsErrors) = 0;
            } else if (strcmp(optarg, "no-column") == 0) {
                OPT_REF(OPT_OFF_ShowColumn) = 0;
            } else if (strcmp(optarg, "column") == 0) {
                OPT_REF(OPT_OFF_ShowColumn) = 1;
            } else if (strcmp(optarg, "no-implicit-function-declaration") == 0
                       || strcmp(optarg, "no-implicit") == 0) {
                warn_implicit = 0;
            } else if (strcmp(optarg, "implicit-function-declaration") == 0
                       || strcmp(optarg, "implicit") == 0) {
                warn_implicit = 1;
            } else if (strcmp(optarg, "commentnest") == 0) {
                /* SAS/C COMMENTNEST - nested block comments. */
                comment_nesting = 1;
            }
            break;
        case '?':
            usage();
            break;
        }
    }
    ac_dbg("acdbg: getopt done\n");
    } /* FE_AC */

#if !defined(AC_HOST_POSIX)
    /* After -I parsing: cclib/compinc/include, then -I dirs, include: last. */
    ac_dbg("acdbg: install_bootstrap_includes\n");
    install_bootstrap_includes();
#endif

    ac_dbg_long("acdbg: optind=", (long)optind);
    ac_dbg_long("acdbg: Quiet=", (long)OPT_REF(OPT_OFF_Quiet));
    ac_dbg_long("acdbg: CompileOnly=", (long)OPT_REF(OPT_OFF_CompileOnly));
    ac_dbg_long("acdbg: Optimize=", (long)OPT_REF(OPT_OFF_Optimize));

    if (frontend_mode == FE_CC && !OPT_REF(OPT_OFF_CompileOnly)
        && !OPT_REF(OPT_OFF_PreprocessOnly))
        link_mode = 1;
    if (OPT_REF(OPT_OFF_PreprocessOnly))
        link_mode = 0;
    if (link_mode) {
        /* -o names the program; each unit gets its own .s */
        link_set_output(outfile);
        outfile[0] = '\0';
    }

    argc -= optind;
    argv += optind;
    ac_dbg_long("acdbg: input files=", (long)argc);
    for (i = 0; i < argc; i++) {
        ac_dbg_long("acdbg: file#", (long)i);
        ac_dbg_s("acdbg:   =", argv[i]);
    }

    for (i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-") == 0) {
            if (used_stdin) {
                fprintf(AC_DIAG_STREAM, "%s: stdin used more than once.\n", progname );
            }
            used_stdin = TRUE;
        }
#if defined(AC_HOST_POSIX)
        else if (access(argv[i], R_OK) == -1) {
            fprintf(AC_DIAG_STREAM, "%s : cannot access %s", progname, argv[i] );
            perror("");
            exit(AC_FAIL);
        }
#endif
    }

    /* Track if any files were successfully processed */
    files_processed = 0;

    for (i = 0; i < argc; i++) {
        if (link_mode) {
            link_default_output(argv[i]);
            if (link_input(argv[i])) {
                files_processed++;
                continue;
            }
            outfile[0] = '\0';
        }
        ac_dbg_s("acdbg: openfiles ", argv[i]);
        /* ERRORREXX: a new build of this unit (before any message). */
        errrexx_begin(strcmp(argv[i], "-") == 0 ? "stdin" : argv[i]);
        if (openfiles(argv[i])) {
            ac_dbg("acdbg: openfiles ok\n");
            files_processed++;
            lineno = 0;
            ac_dbg("acdbg: initsym\n");
            initsym();

            if (OPT_REF(OPT_OFF_PreComp) == 2) {
                ac_dbg_s("acdbg: read_precomp ", prefile);
                read_precomp(prefile);
            }

            ac_dbg("acdbg: install_defines\n");
            install_defines();

            ac_dbg("acdbg: getch\n");
            getch();
            ac_dbg("acdbg: getsym\n");
            getsym();
            if (OPT_REF(OPT_OFF_PreprocessOnly)) {
                pp_dump(output);
            } else {
            ac_dbg("acdbg: compile\n");
            compile();
            }
            ac_dbg("acdbg: compile returned\n");
            ac_getline(1);

            if (!fatal && OPT_REF(OPT_OFF_PreComp) == 1) {
                set_path(prefile, infile);
                makename(prefile, ".pre");
                dump_precomp(prefile);
                set_path(prefile, infile);
                makename(prefile, ".prc");
                fmt_precomp(prefile);
            }

            ac_dbg("acdbg: summary\n");
            summary();
            ac_dbg("acdbg: release_global\n");
            release_global();
            ac_dbg("acdbg: closefiles\n");
            closefiles();
            if (link_mode && strcmp(argv[i], "-") != 0)
                link_add_asm(outfile, 1);
        } else
            ac_dbg("acdbg: openfiles failed\n");
    }

    /* Check if no files were successfully processed */
    if (files_processed == 0) {
        ac_dbg("acdbg: no files compiled\n");
        fprintf(AC_DIAG_STREAM, "%s: error: no files compiled\n", progname);
        exit(AC_FAIL);
    }

    if (link_mode && !fatal && total_errors == 0) {
        fflush(stdout);
        i = link_run(OPT_REF(OPT_OFF_Quiet) || frontend_mode == FE_CC);
        if (i != 0)
            exit(AC_FAIL);
    }

#ifdef AC_HOST_POSIX
    close_stdio();
#endif
    ac_dbg("acdbg: main exit\n");
    /* POSIX exit codes: 0=success, 1=error, 2=usage error */
    if (fatal || total_errors > 0)
        exit(AC_FAIL);
    else
        exit(0);
}

void
usage(void)
{
    int             i;

    if (frontend_mode == FE_CC) {
        usage_cc();
        return;
    }

    /* Index walk - not cp++ - so a zero pointer stride cannot hang. */
    for (i = 0; HelpMsg[i] != NULL; i++)
        fputs(HelpMsg[i], AC_DIAG_STREAM);
    exit(AC_FAIL);
}

void
formsection(char *buffer, char *name, char *ext)
{
    while (*name && *name != '.')
        *buffer++ = *name++;

    while (*ext)
        *buffer++ = *ext++;

    *buffer = '\0';
}

int
openfiles(char *s)
{
    /*
     * Do not fclose(stderr) here.  That was an old ac.lib FILE-table hack
     * to free a slot.  Diagnostics should keep using stderr; modern
     * cclib keeps stdout/stderr as distinct FILE* (shared FileDesc when
     * ErrorOutput == Output), so closing stderr would only drop one
     * ref -- still pointless for the compiler.
     */

    if (!OPT_REF(OPT_OFF_Quiet) && frontend_mode != FE_CC) {
#ifdef AZTEC_C
        fprintf(AC_DIAG_STREAM, VERSION );
        fprintf(AC_DIAG_STREAM, "\nProduced by Paul Petersen and Lionel Hummel.\n" );
        fprintf(AC_DIAG_STREAM, "Based upon prior work by Matthew Brandt and Jeff Lydiatt.\n\n" );
#else
        fputs( VERSION
               "\nProduced by Paul Petersen and Lionel Hummel.\n"
               "Based upon prior work by Matthew Brandt and Jeff Lydiatt.\n"
               "\n", AC_DIAG_STREAM );
#endif
    }

    if (strcmp(s, "-") == 0) {  /* Read from stdin */
        strcpy(infile, "stdin");
        if (outfile[0] == '\0')
            strcpy(outfile, "stdout");
        strcpy(listfile, "stdlist");

        input = stdin;
        output = stdout;
    }
    else {
        set_path(infile, s);
        set_path(listfile, s);
        makename(listfile, ".lis");

        if (outfile[0] == '\0' && OPT_REF(OPT_OFF_PreprocessOnly))
            strcpy(outfile, "stdout");
        if (outfile[0] == '\0') {
            set_path(outfile, s);
            makename(outfile, ".s");
        }

        if ((input = fopen(infile, "r")) == 0) {
            fputs(" can't open input ", AC_DIAG_STREAM);
            fputs(infile, AC_DIAG_STREAM);
            fputs("\n", AC_DIAG_STREAM);
            if (errrexx_active()) {
                char            msg[AC_PATHMAX + 32];

                strcpy(msg, "can't open input ");
                strcat(msg, infile);
                errrexx_message(1, (long) ERR_CANTOPEN + 1, infile, 0, msg);
            }
            fatal = TRUE;
            return 0;
        }

        /*
         * Test the fopen return in a local - do not round-trip through the
         * global (linker name clashes on _output have caused false NULLs
         * after MODE_NEWFILE already created an empty .s on disk).
         */
        {
            FILE *ofp;

            if (strcmp(outfile, "stdout") == 0)
                ofp = stdout;
            else
                ofp = fopen(outfile, "w");
            if (ofp == NULL) {
                fprintf(AC_DIAG_STREAM, " can't create output %s\n", outfile);
                if (errrexx_active()) {
                    char            msg[AC_PATHMAX + 32];

                    strcpy(msg, "can't create output ");
                    strcat(msg, outfile);
                    errrexx_message(1, (long) ERR_CANTOPEN + 1, infile, 0, msg);
                }
                fclose(input);
                fatal = TRUE;
                return 0;
            }
            output = ofp;
        }
    }

    /* FPU code needs a coprocessor-capable CPU: at least 68020. */
    if (OPT_REF(OPT_OFF_MathCall) == MATH_68881
        && OPT_REF(OPT_OFF_Cpu020) < 68020)
        OPT_REF(OPT_OFF_Cpu020) = 68020;

    /* 68020+ code: tell A68k (4.x CPU/MACHINE directive) to accept it. */
    if (OPT_REF(OPT_OFF_Cpu020) >= 68020
        && !OPT_REF(OPT_OFF_PreprocessOnly))
        fprintf(output, "\tMACHINE\t%d\n", OPT_REF(OPT_OFF_Cpu020));
    /* the FPU is separate from the CPU type (68LC040 has none) */
    if (OPT_REF(OPT_OFF_MathCall) == MATH_68881
        && !OPT_REF(OPT_OFF_PreprocessOnly))
        fprintf(output, "\tMACHINE\t68881\n");

    if (OPT_REF(OPT_OFF_List)) {
        if ((list = fopen(listfile, "w")) == NULL) {
            fprintf(AC_DIAG_STREAM, " can't create listing %s\n", listfile);
            fclose(input);
            fclose(output);
            fatal = TRUE;
            return 0;
        }
    }

    curfile = infile;

    if (OPT_REF(OPT_OFF_Debug)) {
        formsection( code_name, infile, "_code" );
        formsection( data_name, infile, "_data" );
        formsection( bss_name, infile, "_bss" );
    }
    /* -data=near: SAS/C's small-data section, one hunk after linking */
    if (OPT_REF(OPT_OFF_DataNear)) {
        strcpy( data_name, "__MERGED" );
        strcpy( bss_name, "__MERGED" );
    }

    return 1;
}

void
makename(char *s, char *e)
{
    char    *p = NULL;

    if (s != NULL && e != NULL) {
        while (*s) {
            if (*s == '.')
                p = s;
            ++s;
        }
        if (p == NULL)
            p = s;

        while (*p++ = *e++);
    }
}

void
summary(void)
{
    if (!OPT_REF(OPT_OFF_Quiet)) {
        /* Print summary in modern format */
        if (total_errors == 0 && total_warnings == 0) {
            fprintf(AC_DIAG_STREAM, "Compilation successful.\n");
        } else {
            if (total_errors > 0) {
                if (total_errors == 1)
                    fprintf(AC_DIAG_STREAM, "1 error");
                else
                    fprintf(AC_DIAG_STREAM, "%d errors", total_errors);
            }
            if (total_warnings > 0) {
                if (total_errors > 0)
                    fprintf(AC_DIAG_STREAM, ", ");
                if (total_warnings == 1)
                    fprintf(AC_DIAG_STREAM, "1 warning");
                else
                    fprintf(AC_DIAG_STREAM, "%d warnings", total_warnings);
            }
            fprintf(AC_DIAG_STREAM, " generated.\n");
        }
    }

    if (OPT_REF(OPT_OFF_List))
        fprintf( list, "\f\n *** global scope symbol table ***\n\n" );
    list_table(&gsyms, 0);
    if (OPT_REF(OPT_OFF_List))
        fprintf( list, "\n *** structures and unions ***\n\n" );
    list_table(&tagtable, 0);
    if (!OPT_REF(OPT_OFF_PreprocessOnly))
        fprintf( output, "\tEND\n" );
}


void
closefiles(void)
{
    fclose(input);
    if (output != stdout)
        fclose(output);
    if (OPT_REF(OPT_OFF_List))
        fclose(list);
}
