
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
 * $Log:	GetSym.c,v $
 * Revision 3.33  90/04/05  22:34:48  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:24:30  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * GetSym.c
 * 
 * A hodgepodge of routines for advanced input, error handling, and init's.
 * Oh yeah, it also contains the lexical analyzer.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    <ctype.h>
#include    <assert.h>

#include    "host_posix.h"

#define GENERATE_TIME

#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"
#include    "FrontEnd.h"
#include    "ErrRexx.h"
#include    "PpToken.h"

extern int      in_function;    /* Func.c */

#define LINDEPTH    64

extern char    *itoa();
extern SYM     *search();
extern char    *prepdefine();
extern int      pragma_alias();
extern char    *litlate();
extern char    *fgets();

extern TABLE             tagtable;
extern unsigned char    *lptr;           /* shared with preproc */
extern FILE             *inclfile[];   /* shared with preproc */
extern int               inclline[];
extern char             *inclname[];

extern int      incldepth;  /* shared with preproc */
extern int      inpreproc;  /* shared with preproc */
extern int      oneline;    /* shared with preproc */
extern enum e_pm premode;   /* shared with preproc */
extern enum e_ps prestat;   /* shared with preproc */

extern char     __linebuf[];
extern char     __filebuf[];
extern char     __datebuf[];
extern char     __funcbuf[];
extern char     __timebuf[];

#define MAX_ERRORS  80

int             fatal = FALSE;
static int      errno[MAX_ERRORS];
static char    *errxx[MAX_ERRORS];

static int      numerrs;

/*
 * One-token pushback for sizeof() disambiguation (type vs unary expr).
 * Stores the current token; the next getsym() restores it.
 */
/* real literal digits: see rd_value() */
static int      rd_on;          /* getbase records decimal digits */
static int      rd_ndig;        /* significant digits kept */
static long     rd_exp;         /* decimal exponent of rd_hi:rd_lo */
static unsigned long rd_hi, rd_lo;
static int      rd_dropnz;      /* a nonzero digit was dropped */
static void     rd_digit();

static int      unget_valid = 0;
static int      unget_st;
static long     unget_ival;
static long     unget_ival_hi;
static int      unget_ival_unsigned;
static int      unget_rval_float_suffix;
static double   unget_rval;
static char     unget_lastid[MAX_IDP1];
static char     unget_laststr[MAX_STLP1];
static int      unget_laststr_len;

void
ungetsym()
{
    if (unget_valid)
        return;
    unget_st = lastst;
    unget_ival = ival;
    unget_ival_hi = ival_hi;
    unget_ival_unsigned = ival_unsigned;
    unget_rval_float_suffix = rval_float_suffix;
    unget_rval = rval;
    strcpy(unget_lastid, lastid);
    memcpy(unget_laststr, laststr, (size_t) laststr_len + 1);
    unget_laststr_len = laststr_len;
    unget_valid = 1;
}

char           *in_line;       /* MAX_LINE bytes, pp_alloc_buffers() */
int             in_line_used;
int             in_comment = FALSE;
/*
 * SAS/C COMMENTNEST: when non-zero, block comments nest.  Default 0 so
 * existing comments that mention globs like bootstrap/ac/*.s still end
 * at the first star-slash (C89 / GCC).  Enable with -Wcommentnest.
 */
int             comment_nesting = 0;
/* warn when a call makes an implicit extern int f() (-Wno-implicit-...) */
int             warn_implicit = 1;
int             total_errors = 0;
int             total_warnings = 0;
int             join_line = FALSE;
int             lstackptr = 0;  /* substitution stack pointer   */
int             dbxlnum = 0;    /* Line number for DBX      */
int             current_column = 1;  /* Current column position */
unsigned char  *linstack[LINDEPTH]; /* stack for substitutions      */
unsigned char   chstack[LINDEPTH];  /* place to save lastch     */
/* the macros each substitution came from (PpToken.h) */
static struct pp_hide *hidestack[LINDEPTH];

/*
 * Amiga source is Latin-1.  UTF-8 from modern editors is common in comments;
 * warn once per line and skip sequences so they do not become ERR_ILLCHAR.
 */
static int      utf8_warned_line = -1;

#define MAXERR  30

static char    *errmsg[] =
{
    "Syntax",
    "Bad Character",
    "Floating Point Error",
    "Bad Type",
    "Undefined Symbol",
    "Duplicate Symbol",
    "Punctuation",
    "Identifier expected",
    "Not initialized",
    "Incomplete",
    "Bad initialization",
    "Init size",
    "Bad Class statement",
    "Bad Block",
    "No Pointer",
    "No Function",
    "No Member",
    "L-Value expected",
    "Dereferencing error",
    "Mismatch",
    "Expression expected",
    "While expected",
    "No case",
    "Duplicate case",
    "Label error",
    "Preprocessor error",
    "Include file error",
    "Can't open include file",
    "Define error",
    "Prototype mismatch",
    "static assertion failed",
};

#ifdef GENERATE_TIME

void
time_and_date()
{
    /*
     * Use compiler builtins, not struct tm: SDK time.h is often incomplete
     * when ac-self compiles this file (tm_mon etc. -> No Member).
     */
    strcpy(__datebuf, "\"" __DATE__ "\"");
    strcpy(__timebuf, "\"" __TIME__ "\"");
}

#endif

void
install_defines()
{
    SYM *sp;

    strcpy(__linebuf, itoa(dbxlnum));
    padstr(__filebuf, curfile);

    padstr(__funcbuf, "**PDC**");

#ifdef GENERATE_TIME
    time_and_date();
#endif

    setdefine("__LINE__", __linebuf);
    setdefine("__FILE__", __filebuf);
    setdefine("__DATE__", __datebuf);
    setdefine("__TIME__", __timebuf);
    setdefine("__FUNC__", __funcbuf);
    setdefine("__STDC__", " 1 ");
    /*
     * C99 subset is intentional (long long, inline, //, mixed decls, ...).
     * No L suffix: some #if paths historically left L as a stray id token.
     */
    setdefine("__STDC_VERSION__", " 199901 ");
    /* Freestanding / unsupported C11+ features on Amiga AC */
    setdefine("__STDC_NO_ATOMICS__", " 1 ");
    setdefine("__STDC_NO_THREADS__", " 1 ");
    setdefine("__STDC_NO_COMPLEX__", " 1 ");
    setdefine("__STDC_NO_VLA__", " 1 ");
    setdefine("__AC__", " 1 ");
    setdefine("__PDC__", " 1 ");
    setdefine("pdc", " 1 ");
    setdefine("amiga", " 1 ");
    setdefine("__AMIGA__", " 1 ");
    setdefine("__amigaos__", " 1 ");
    setdefine("_AMIGA", " 1 ");
    setdefine("_M68000", " 1 ");
    /* SAS/C CPU= macros (manual table 8.3): each implies those below it */
    {
        int             cpu;

        cpu = OPT_REF(OPT_OFF_Cpu020);
        if (cpu >= 68010)
            setdefine("_M68010", " 1 ");
        if (cpu >= 68020)
            setdefine("_M68020", " 1 ");
        if (cpu >= 68030)
            setdefine("_M68030", " 1 ");
        if (cpu >= 68040)
            setdefine("_M68040", " 1 ");
    }
    setdefine("__SASC", " 1 ");
    setdefine("_SASC", " 1 ");
    setdefine("__SASC__", " 1 ");
    /*
     * SAS/C 6.x: NDK and AmiSSL pragmas/*.h give the varargs tag stubs
     * (#pragma tagcall ... OpenWindowTags) only under __SASC_60.
     */
    setdefine("__SASC_60", " 1 ");
    /*
     * NDK proto/*.h: without this, __SASC takes `#pragma syscall Func off mask`
     * (exec_pragmas.h).  SAS/C sets __USE_SYSBASE so proto uses
     * `#pragma libcall SysBase ...` (exec_sysbase_pragmas.h).
     */
    setdefine("__USE_SYSBASE", " 1 ");
    /* SAS/C: BENCH_COMPILER uses STR(__VERSION__) "." STR(__REVISION__) */
    setdefine("__VERSION__", " 4 ");
    setdefine("__REVISION__", " 1 ");


    if (Options.Builtin) {
        setdefine("strcmp", "__BUILTIN_strcmp");
        setdefine("strcpy", "__BUILTIN_strcpy");
        setdefine("strlen", "__BUILTIN_strlen");
        setdefine("strcat", "__BUILTIN_strcat");
        setdefine("bcopy", "__BUILTIN_bcopy");
        setdefine("bzero", "__BUILTIN_bzero");
    }
    for (sp = cmd_defsyms.head; sp != NULL; sp = sp->next) {
        if (search(sp->name, defsyms.head) != NULL) 
            remove_symbol( sp->name, &defsyms );
        if (sp->value.s != NULL)
            setdefine( sp->name, sp->value.s );
        else
            setdefine( sp->name, " 1 " );
    }
    for (sp = cmd_undefsyms.head; sp != NULL; sp = sp->next) 
        remove_symbol( sp->name, &defsyms );
}

/*
 * utf8_lead_len - return 2..4 if c starts a UTF-8 sequence, else 0.
 * Lone 0x80-0xFF Latin-1 bytes return 0 (Amiga-native text).
 */
static int
utf8_lead_len(c)
    int             c;
{
    if (c >= 0xc2 && c <= 0xdf)
        return 2;
    if (c >= 0xe0 && c <= 0xef)
        return 3;
    if (c >= 0xf0 && c <= 0xf4)
        return 4;
    return 0;
}

static void
warn_utf8_if_needed()
{
    if (utf8_warned_line == lineno)
        return;
    utf8_warned_line = lineno;
    warning(99,
        "UTF-8 encoding in source (Amiga expects Latin-1); skipping multi-byte sequence");
}

static void
warn_nonascii_token()
{
    if (utf8_warned_line == lineno)
        return;
    utf8_warned_line = lineno;
    warning(99,
        "non-ASCII byte in source token skipped (Latin-1 OK in strings/comments)");
}

void
initsym()
{
    defsyms.head = defsyms.tail = NULL;
    tagtable.head = tagtable.tail = NULL;
    lsyms.head = lsyms.tail = NULL;
    labsyms.head = labsyms.tail = NULL;
    gsyms.head = gsyms.tail = NULL;
    cmd_local.head = cmd_local.tail = NULL;

    in_line[0] = '\0';
    lptr = (unsigned char *) in_line;
    nextlabel = 1;
    numerrs = 0;
    total_errors = 0;
    lineno = 0;
    dbxlnum = 0;
    utf8_warned_line = -1;
    fatal = FALSE;
    libpragma = NULL;
    flibpragma = NULL;  /* AC LINK a.c b.c: a.c's entries were freed */
}

/*
 * A directive line can open a block comment that ends on a later line:
 *     #endif  /- first line
 *              * second line -/
 * Directive handlers discard the rest of their line, so the lexer never
 * sees the opening slash-star.  ac_getline() checks each directive line
 * when moving past it and, if a comment is left open, blanks the
 * following lines up to and including the closing star-slash.
 */
int             pp_line_directive = FALSE;  /* dodefine clears it */
static int      pp_cont_comment = FALSE;

static int
comment_after(p, open)
    char           *p;
    int             open;
{
    int             q;

    q = 0;
    for (; *p != '\0'; p++) {
        if (open) {
            if (p[0] == '*' && p[1] == '/') {
                open = FALSE;
                p++;
            }
        }
        else if (q != 0) {
            if (*p == '\\' && p[1] != '\0')
                p++;
            else if (*p == q)
                q = 0;
        }
        else if (*p == '"' || *p == '\'')
            q = *p;
        else if (p[0] == '/' && p[1] == '/')
            break;
        else if (p[0] == '/' && p[1] == '*') {
            open = TRUE;
            p++;
        }
    }
    return open;
}

/*
 * C89 2.1.1.2 phase 2: a backslash at the end of a line joins it to the
 * next.  Returns the number of extra physical lines read; ac_getline adds
 * them to the line count before the following line, so diagnostics give
 * the logical line's first line.
 */
static int      splice_lines = 0;

static int
splice_line()
{
    int             n, k, len, seg, quote;
    char           *p;

    n = 0;
    seg = 0;
    quote = 0;
    for (;;) {
        len = (int) strlen(in_line);
        if (len >= 2 && in_line[len - 2] == '\\' && in_line[len - 1] == '\n')
            k = len - 2;
        else if (len >= 3 && in_line[len - 3] == '\\' && in_line[len - 2] == '\r'
                 && in_line[len - 1] == '\n')
            k = len - 3;
        else
            break;
        /*
         * Long macros line their backslashes up: outside a string one
         * blank before the backslash is as good as sixty, and MAX_LINE
         * goes further.
         */
        for (p = in_line + seg; p < in_line + k; p++) {
            if (quote != 0 && *p == '\\' && p + 1 < in_line + k)
                ++p;
            else if (quote != 0) {
                if (*p == quote)
                    quote = 0;
            }
            else if (*p == '"' || *p == '\'')
                quote = *p;
        }
        if (quote == 0)
            while (k >= 2 && (in_line[k - 1] == ' ' || in_line[k - 1] == '\t')
                   && (in_line[k - 2] == ' ' || in_line[k - 2] == '\t'))
                --k;
        seg = k;
        if (k >= MAX_LINE - 8)
            break;              /* no room: leave the backslash */
        if (fgets(in_line + k, MAX_LINE - 1 - k, input) == NULL) {
            in_line[k] = '\n';
            in_line[k + 1] = '\0';
            break;
        }
        n++;
    }
    return n;
}

static int
line_opens_comment(p)
    char           *p;
{
    return comment_after(p, FALSE);
}

/*
 * Block comments in lines skipped by #if 0 and friends: a line starting
 * with # inside such a comment is not a directive.
 */
static int      skip_comment = FALSE;

/* Blank in_line up to the end of a continued comment; TRUE if it ended. */
static int
skip_cont_comment()
{
    char           *p;

    for (p = in_line; *p != '\0'; p++)
        if (p[0] == '*' && p[1] == '/') {
            p += 2;
            memset(in_line, ' ', (size_t) (p - in_line));
            return TRUE;
        }
    strcpy(in_line, "\n");
    return FALSE;
}

/* the result of the latest ac_getline(): 1 at end of input */
static int      getline_rv = 0;

extern void     preprocess();

/*
 * A directive handler ends by asking for the next line.  It used to call
 * ac_getline() itself, so every directive line nested another
 * ac_getline -> preprocess -> handler frame: a long run of #define/#if
 * lines (mbed TLS config headers) overflowed the SAS/C stack check.
 * Handlers now call pp_tail_getline(), which records the request here
 * (0 none, 1 listflag FALSE, 2 listflag TRUE) and ac_getline() reads the
 * next line in its own loop.  Calls that need the next line's text at
 * once (continuations) still call ac_getline().
 */
int             pp_next_line = 0;

void
pp_tail_getline(listflag)
    int             listflag;
{
    oneline = FALSE;    /* the directive is done, whichever path ended it */
    pp_next_line = listflag ? 2 : 1;
}

int
ac_getline(listflag)
    int             listflag;
{
    int             err, i;
    char            rv, *s, *data;

    for (;;) {
        if (pp_line_directive) {
            pp_line_directive = FALSE;
            if (line_opens_comment(in_line))
                pp_cont_comment = TRUE;
        }
        if (Options.List && listflag && lineno > 0) {
            fprintf(list, "%-6d\t%s", lineno, in_line);
        }

        if (numerrs) {

            /*
             * Print where any error(s) was (were) found:
             */
            if (!(Options.List && listflag)) {
                if (numerrs == 1)
                    fprintf(AC_DIAG_STREAM, "\nError in " );
                else
                    fprintf(AC_DIAG_STREAM, "\nErrors in " );
                if (lineno > 0) {
                    fprintf(AC_DIAG_STREAM, "line %d of ", lineno);
                }
                fprintf(AC_DIAG_STREAM, "%s:\n%s", curfile, in_line);
            }

            /*
             * Describe the errors:
             */
            for (i = 0; numerrs--; ++i) {
                err = errno[i];
                s = (char *) " *** error ";
                fprintf(AC_DIAG_STREAM, "%s%d", s, err);
                if (err <= MAXERR) {
                    fprintf(AC_DIAG_STREAM, " %s", errmsg[err]);
                    if (errxx[i] != NULL) {
                        fprintf(AC_DIAG_STREAM, " : %s", errxx[i]);
                    }
                }
                else {
                    if (Options.List && listflag && lineno > 0) {
                        fprintf(list, "%s%d\n", s, err);
                        if (errxx[i] != NULL) {
                            fprintf(list, " : %s", errxx[i]);
                        }
                        fprintf( list, "\n" );
                    }
                }
                fprintf(AC_DIAG_STREAM, "\n" );
            }
        }

        numerrs = 0;
        ++lineno;
        current_column = 1;  /* Reset column position at start of new line */

        lineno += splice_lines;
        dbxlnum += splice_lines;
        splice_lines = 0;
        data = fgets(in_line, MAX_LINE - 1, input);
        if (data != NULL)
            splice_lines = splice_line();

        in_line_used = 0;
        if (data != NULL && pp_cont_comment && skip_cont_comment())
            pp_cont_comment = FALSE;
        rv = feof(input);
        if (data == NULL && rv && incldepth > 0) {
            fclose(input);
            input = inclfile[--incldepth];
            lineno = dbxlnum = inclline[incldepth];
            splice_lines = 0;
            curfile = inclname[incldepth];
            padstr( __filebuf, curfile );
            strcpy( __linebuf, itoa(dbxlnum));
            listflag = 0;           /* go on in the includer */
            continue;
        }

        if (data == NULL && rv)
            return getline_rv = 1;

        ++dbxlnum;
        strcpy(__linebuf, itoa(dbxlnum));

        lptr = (unsigned char *) in_line;
        /* Strip UTF-8 BOM at start of a file (line 1). */
        if (lineno == 1 && lptr[0] == 0xef && lptr[1] == 0xbb && lptr[2] == 0xbf) {
            warn_utf8_if_needed();
            lptr += 3;
        }
        /*
         * UTF-8 in a comment is skipped with the comment, and in a string
         * its bytes are kept as they are: neither is worth a warning.  A
         * sequence outside both is warned about where it is skipped.
         */
        /*
         * C89/SAS/C: whitespace may precede `#` on a directive line
         * (NDK devices/newstyle.h uses a leading space before #ifndef).
         */
        {
            unsigned char  *p;

            p = lptr;
            while (*p == ' ' || *p == '\t')
                p++;
            if (prestat == ps_ignore) {
                i = skip_comment;
                skip_comment = comment_after(in_line, skip_comment);
                if (i)
                    continue;       /* line starts inside a comment */
                if (*p == '#')
                    skip_comment = FALSE;   /* pp_cont_comment's job */
            } else
                skip_comment = FALSE;
            if (*p == '#' && !in_comment) {
                lptr = p;
                pp_line_directive = TRUE;
                /*
                 * preprocess() is void: its handlers end by reading the
                 * next line with ac_getline(), whose result (1 = end of
                 * input) is in getline_rv.  "return preprocess();" took
                 * whatever D0 held - often nonzero under SAS/C, and getch()
                 * then ended the compile after a directive: no .s written.
                 */
                getline_rv = 0;
                pp_next_line = 0;
                preprocess();
                if (pp_next_line == 0)
                    return getline_rv;
                listflag = pp_next_line - 1;
                pp_next_line = 0;
                continue;
            }
        }
        if (prestat != ps_ignore)
            break;
    }
    return getline_rv = 0;
}

/*
 * getch - basic get character routine.
 */

int
getch()
{
    while ((lastch = *lptr++) == '\0') {
        if (lstackptr > 0) {
            lptr = linstack[--lstackptr];
            lastch = chstack[lstackptr];
            /* Update column position */
            if (lastch == '\n') {
                current_column = 1;
            } else if (lastch != '\r') {
                current_column++;
            }
            return lastch;
        }
        if (oneline)
            return lastch = -1;
        if (ac_getline(incldepth == 0))
            return lastch = -1;
    }
    
    /* Update column position */
    if (lastch == '\n') {
        current_column = 1;
    } else if (lastch != '\r') {
        current_column++;
    }
    
    return lastch;
}

/*
 * joinch - basic get character routine, will NOT obey oneline.
 */

int
joinch()
{
    while ((lastch = *lptr++) == '\0') {
        if (lstackptr > 0) {
            lptr = linstack[--lstackptr];
            lastch = chstack[lstackptr];
            return lastch;
        }
        if (ac_getline(incldepth == 0))
            return lastch = -1;
    }
    return lastch;
}

/*
 * ERRORREXX: send a diagnostic to the acmsg message browser (ErrRexx.c).
 * The text is what the console shows after the position: the message and,
 * in brackets, the error class errmsg[n]; n outside 0..MAXERR (-1 for
 * messages that have no class) adds no class.  The message number sent is
 * n + 1 (AC's own numbering, 0 for no class).  An empty message with no
 * class is sent as plain "error" / "warning".  Does nothing unless
 * ERRORREXX was asked for.
 */
#define RXTEXT_MSG  600
#define RXTEXT_MAX  700

static void
diag_rexx(is_error, n, msg, filename, line)
    int             is_error;
    int             n;
    char           *msg;
    char           *filename;
    int             line;
{
    char            text[RXTEXT_MAX];
    int             len;

    if (!errrexx_active())
        return;
    if (msg != NULL && msg[0] != '\0') {
        len = (int) strlen(msg);
        if (len > RXTEXT_MSG)
            len = RXTEXT_MSG;
        memcpy(text, msg, (size_t) len);
        text[len] = '\0';
        if (n >= 0 && n <= MAXERR) {
            strcat(text, " (");
            strcat(text, errmsg[n]);
            strcat(text, ")");
        }
    } else if (n >= 0 && n <= MAXERR) {
        strcpy(text, errmsg[n]);
    } else {
        strcpy(text, is_error ? "error" : "warning");
    }
    errrexx_message(is_error, (n >= 0 && n <= MAXERR) ? (long) n + 1 : 0L,
                    filename != NULL ? filename : curfile, line, text);
}

/*
 * error - print error information
 */

void
fatal_error(n, msg)
    int             n;
    char           *msg;
{
    fatal = TRUE;

    /* Queued for the next line's report; ERRORREXX hears of it now. */
    diag_rexx(1, n, msg, curfile, lineno);

    if (numerrs < MAX_ERRORS) {
        errno[numerrs] = n;
        errxx[numerrs] = msg;
        ++numerrs;
        ++total_errors;
    }
}

void
error(n, msg)
    int             n;
    char           *msg;
{
    static int      prev_line;
    static int      prev_col;
    static int      repeats;

    /*
     * Recovery that does not consume lastst reprints the same place
     * forever (lha_glue STUB macros: Punctuation / Expression expected
     * on one column).  Same line+column a few times means we are stuck.
     */
    if (lineno == prev_line && current_column == prev_col) {
        repeats++;
        if (repeats >= 6) {
            fatal = TRUE;
            lastst = eof;
            fprintf(AC_DIAG_STREAM,
                    "%s:%d:%d: error: repeated error, aborting\n",
                    curfile != NULL ? curfile : "", lineno,
                    current_column);
            diag_rexx(1, -1, "repeated error, aborting", curfile, lineno);
            ++total_errors;
            return;
        }
    } else {
        repeats = 0;
        prev_line = lineno;
        prev_col = current_column;
    }

    if (numerrs < MAX_ERRORS) {
        errno[numerrs] = n;
        errxx[numerrs] = msg;
        ++numerrs;
        ++total_errors;
    }
    /* Also print the error immediately using the new format */
    error_at_line(n, msg, NULL, 0, 0);
}

void
warning(n, msg)
    int             n;
    char           *msg;
{
    /* Print warning immediately using the new format */
    warning_at_line(n, msg, NULL, 0, 0);
}

static void
diag_puts_msg(n, msg)
    int             n;
    char           *msg;
{
    /* needpunc() and others pass NULL; Amiga %s of NULL is "***NULL POINTER***". */
    if (msg != NULL && msg[0] != '\0') {
        fprintf(AC_DIAG_STREAM, "%s", msg);
        if (n <= MAXERR)
            fprintf(AC_DIAG_STREAM, " (%s)", errmsg[n]);
    } else if (n <= MAXERR) {
        fprintf(AC_DIAG_STREAM, "%s", errmsg[n]);
    }
}

void
error_at_line(n, msg, filename, line, column)
    int             n;
    char           *msg;
    char           *filename;
    int             line;
    int             column;
{
    int             fmt;

    /* Print error in selected format.  cc front-end always uses gcc shape. */
    if (filename == NULL) filename = curfile;
    if (line <= 0) line = lineno;
    if (column <= 0) column = current_column;
    
    fmt = Options.OutputFormat;
    if (frontend_mode == FE_CC)
        fmt = 0;

    diag_rexx(1, n, msg, filename, line);

    switch (fmt) {
    case 0: /* GCC format */
        if (Options.ShowColumn) {
            fprintf(AC_DIAG_STREAM, "%s:%d:%d: error: ", filename, line, column);
        } else {
            fprintf(AC_DIAG_STREAM, "%s:%d: error: ", filename, line);
        }
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    case 1: /* SASC format */
        fprintf(AC_DIAG_STREAM, "%s(%d", filename, line);
        if (Options.ShowColumn) {
            fprintf(AC_DIAG_STREAM, ",%d", column);
        }
        fprintf(AC_DIAG_STREAM, ") : error: ");
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    case 2: /* PDC format */
    default:
        fprintf(AC_DIAG_STREAM, "Error in %s:%d: ", filename, line);
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    }
}

void
warning_at_line(n, msg, filename, line, column)
    int             n;
    char           *msg;
    char           *filename;
    int             line;
    int             column;
{
    int             fmt;

    if (filename == NULL) filename = curfile;
    if (line <= 0) line = lineno;
    if (column <= 0) column = current_column;

    fmt = Options.OutputFormat;
    if (frontend_mode == FE_CC)
        fmt = 0;

    diag_rexx(0, n, msg, filename, line);

    switch (fmt) {
    case 0: /* GCC format */
        if (Options.ShowColumn) {
            fprintf(AC_DIAG_STREAM, "%s:%d:%d: warning: ", filename, line, column);
        } else {
            fprintf(AC_DIAG_STREAM, "%s:%d: warning: ", filename, line);
        }
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    case 1: /* SASC format */
        fprintf(AC_DIAG_STREAM, "%s(%d", filename, line);
        if (Options.ShowColumn) {
            fprintf(AC_DIAG_STREAM, ",%d", column);
        }
        fprintf(AC_DIAG_STREAM, ") : warning: ");
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    case 2: /* PDC format */
    default:
        fprintf(AC_DIAG_STREAM, "Warning in %s:%d: ", filename, line);
        diag_puts_msg(n, msg);
        fprintf(AC_DIAG_STREAM, "\n");
        break;
    }
    
    ++total_warnings;
    
    /* Treat warnings as errors if requested */
    if (Options.WarningsAsErrors) {
        ++total_errors;
    }
}

#ifndef isidch
int
isidch( x )
    int x;
{
    /*
     * ASCII-only: do not use isalpha/isdigit via cclib `_type`.  A bad
     * `_type` pointer makes identifiers fail to tokenize and every decl
     * looks like Punctuation (NDK types.h / self-host fallout).
     */
    return (x == '$' || x == '_'
        || (x >= 'A' && x <= 'Z')
        || (x >= 'a' && x <= 'z')
        || (x >= '0' && x <= '9'));
}
#endif

/*
 * pp_isspace - whitespace for the lexer without ctype `_type`.
 * Includes newline so tokens may span lines outside #if (oneline).
 */
static int
pp_isspace(c)
    int             c;
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r'
        || c == '\f' || c == '\v';
}

/*
 * getid - get an identifier.
 * 
 * identifiers are any isidch conglomerate that doesn't start with a numeric
 * character. this set INCLUDES keywords.
 */

void 
getid()
{
    int             i = 0;

    lastst = id;
    while (isidch(lastch)) {
        if (i < MAX_ID)
            lastid[i++] = lastch;
        getch();
    }
    lastid[i] = '\0';
}

int
gethex_ch()
{
    int     j, v = 0;

    for (j = 0; j < 2; ++j) {
        if (lastch <= '9' && lastch >= '0')
            v = (v << 4) + lastch - '0';
        else if (lastch <= 'f' && lastch >= 'a')
            v = (v << 4) + lastch - 'a' + 10;
        else if (lastch <= 'F' && lastch >= 'A')
            v = (v << 4) + lastch - 'A' + 10;
        else
            break;
        getch();
    }
    return (v);
}

int
getoct_ch()
{
    int     j, v = 0;

    for (j = 0; j < 3; ++j) {
        if (lastch == 'x' && v == 0) {
            getch();
            return( gethex_ch() );
        }
        if (lastch > '7' || lastch < '0')
            break;
        v = (v << 3) + lastch - '0';
        getch();
    }
    return( v );
}

/*
 * getsch - get a character in a quoted string.
 * 
 * this routine handles all of the escape mechanisms for characters in strings
 * and character constants.
 */
int
getsch()
{               /* return an in-quote character */
    register int    i;

    if (lastch == '\n')
        return -1;
    if (lastch != '\\') {
        i = lastch;
        getch();
        return i;
    }

    getch();        /* get an escaped character */

    if (lastch == 'x' || (lastch >= '0' && lastch <= '9')) 
        return( getoct_ch() );

    i = lastch;
    getch();
    if (i == '\n')
        return getsch();

    switch (i) {
    case 'a':
        return '\a';
    case 'b':
        return '\b';
    case 'f':
        return '\f';
    case 'n':
        return '\n';
    case 'r':
        return '\r';
    case 't':
        return '\t';
    case 'v':
        return '\v';
    default:
        return i;
    }
}

int
radix36(c)
    char            c;
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return -1;
}

/*
 * getbase - get an integer in any base.
 *
 * Accumulates into the 64-bit pair (ival_hi, ival) using only 32-bit
 * arithmetic so SAS/C / Amiga hosts without long long still work.
 */

void
getbase(b)
    char            b;
{
    register long   j;
    unsigned long   base;
    unsigned long   lo, hi;
    unsigned long   a0, a1, b0, b1, p0, p1, p2, c;

    base = (unsigned long) b;
    lo = 0;
    hi = 0;
    while (isidch(lastch) || lastch == '\'') {
        /* C23 digit separators: skip ' between digits (1'000, 0xFF'FF). */
        if (lastch == '\'') {
            getch();
            if (!isidch(lastch))
                break;
            continue;
        }
        if ((j = radix36(lastch)) < b) {
            if (rd_on)
                rd_digit((int) j, 0);
            /*
             * (hi:lo) = (hi:lo) * base + digit  via 16-bit partial products.
             */
            a0 = lo & 0xffffUL;
            a1 = (lo >> 16) & 0xffffUL;
            b0 = base & 0xffffUL;
            b1 = (base >> 16) & 0xffffUL;
            p0 = a0 * b0;
            p1 = a0 * b1 + a1 * b0;
            p2 = a1 * b1;
            c = (p0 >> 16) + (p1 & 0xffffUL);
            lo = (p0 & 0xffffUL) | ((c & 0xffffUL) << 16);
            c = (c >> 16) + (p1 >> 16) + p2;
            hi = (hi * base + c) & 0xffffffffUL;
            /* 32-bit halves even where the host long is 64 bits */
            lo = (lo + (unsigned long) j) & 0xffffffffUL;
            if (lo < (unsigned long) j)
                hi = (hi + 1) & 0xffffffffUL;
            getch();
        }
        else
            break;
    }
    ival = (long) lo;
    ival_hi = (long) hi;
    lastst = iconst;
}

/*
 * Real literals.  The significant decimal digits are gathered exactly,
 * up to 19 of them, as a 64-bit integer (rd_hi:rd_lo) with a decimal
 * exponent; rd_value() turns that into one double and scales it by
 * exact powers of ten (10^0..10^22 are exact doubles).  That is correctly
 * rounded for up to 15 digits and |exponent| <= 22, and within an ulp
 * otherwise.  No floating literals here: ac-self compiles this file, and
 * a literal would re-enter this code while lexing it.
 */

static void
rd_reset()
{
    rd_on = 1;
    rd_ndig = 0;
    rd_exp = 0;
    rd_hi = 0;
    rd_lo = 0;
    rd_dropnz = 0;
}

/* one digit of the integer part (frac 0) or of the fraction (frac 1) */
static void
rd_digit(d, frac)
    int             d, frac;
{
    unsigned long   p0, p1, c;

    if (rd_ndig == 0 && d == 0) {       /* leading zero */
        if (frac)
            --rd_exp;
        return;
    }
    if (rd_ndig >= 19) {                /* beyond 64 bits: dropped */
        if (d != 0)
            rd_dropnz = 1;
        if (!frac)
            ++rd_exp;
        return;
    }
    /* (hi:lo) = (hi:lo) * 10 + d, 16 bits at a time */
    p0 = (rd_lo & 0xffffUL) * 10UL + (unsigned long) d;
    p1 = ((rd_lo >> 16) & 0xffffUL) * 10UL + (p0 >> 16);
    rd_lo = ((p1 & 0xffffUL) << 16) | (p0 & 0xffffUL);
    c = p1 >> 16;
    rd_hi = (rd_hi * 10UL + c) & 0xffffffffUL;
    ++rd_ndig;
    if (frac)
        --rd_exp;
}

/*
 * Exact conversion: a big integer B (16-bit limbs, least significant
 * first) with value B * 2^rd_bexp, plus a sticky bit for any nonzero
 * remainder, rounded once to the nearest double (ties to even).
 */
#define RD_LIMBS    100
static unsigned long rd_bn[RD_LIMBS];
static int      rd_nl;          /* limbs in use */
static long     rd_bexp;
static int      rd_sticky;

static void
bn_muladd(m, a)
    unsigned long   m, a;
{
    int             i;
    unsigned long   c;

    c = a;
    for (i = 0; i < rd_nl; i++) {
        c += rd_bn[i] * m;
        rd_bn[i] = c & 0xffffUL;
        c >>= 16;
    }
    while (c != 0 && rd_nl < RD_LIMBS) {
        rd_bn[rd_nl++] = c & 0xffffUL;
        c >>= 16;
    }
}

static void
bn_div10()
{
    int             i;
    unsigned long   r;

    r = 0;
    for (i = rd_nl - 1; i >= 0; i--) {
        r = (r << 16) | rd_bn[i];
        rd_bn[i] = r / 10UL;
        r = r % 10UL;
    }
    while (rd_nl > 0 && rd_bn[rd_nl - 1] == 0)
        --rd_nl;
    if (r != 0)
        rd_sticky = 1;
}

static int
bn_bit(i)
    long            i;
{
    if (i < 0 || i >= (long) rd_nl * 16)
        return 0;
    return (int) ((rd_bn[i >> 4] >> (i & 15)) & 1UL);
}

extern void     words_dbl();    /* OutCode.c */

/* hexadecimal: rd_hi:rd_lo is the mantissa, and the value * 2^e10 */
static int      rd_hex;

static double
rd_value(e10)
    long            e10;
{
    double          d;
    unsigned int    w[2];
    unsigned long   mhi, mlo, be;
    long            e, k, t, sh, i;
    int             half, rest;

    rd_on = 0;
    w[0] = 0;
    w[1] = 0;
    e = rd_exp + e10;
    if (rd_hex)
        e = 0;
    if ((rd_hex ? (rd_hi | rd_lo) == 0 : rd_ndig == 0) || e < -400)
        goto done;                      /* zero */
    if (e > 400) {
        w[0] = 0x7ff00000UL;            /* infinity */
        goto done;
    }
    /* B = mantissa (64 bits) */
    rd_nl = 4;
    rd_bn[0] = rd_lo & 0xffffUL;
    rd_bn[1] = (rd_lo >> 16) & 0xffffUL;
    rd_bn[2] = rd_hi & 0xffffUL;
    rd_bn[3] = (rd_hi >> 16) & 0xffffUL;
    rd_bexp = rd_hex ? rd_exp + e10 : 0;
    rd_sticky = rd_dropnz;
    if (e >= 0) {
        for (i = 0; i < e; i++)
            bn_muladd(10UL, 0UL);
    }
    else {
        /* B * 2^k / 10^-e keeps 64+ quotient bits: log2(10) < 10/3 */
        k = ((-e) * 10) / 3 + 70;
        for (i = 0; i < k / 16; i++)
            bn_muladd(65536UL, 0UL);
        for (i = 0; i < k % 16; i++)
            bn_muladd(2UL, 0UL);
        rd_bexp = -k;
        for (i = 0; i < -e; i++)
            bn_div10();
    }
    for (t = (long) rd_nl * 16 - 1; t >= 0 && !bn_bit(t); t--)
        ;
    if (t < 0)
        goto done;
    /* drop sh bits: keep 53, or fewer for a denormal (2^-1074 units) */
    sh = t - 52;
    if (sh < -1074 - rd_bexp)
        sh = -1074 - rd_bexp;
    mhi = 0;
    mlo = 0;
    for (i = 52; i >= 0; i--) {
        if (i >= 32)
            mhi = (mhi << 1) | (unsigned long) bn_bit(i + sh);
        else
            mlo = ((mlo << 1) | (unsigned long) bn_bit(i + sh)) & 0xffffffffUL;
    }
    if (sh > 0) {
        half = bn_bit(sh - 1);
        rest = rd_sticky;
        for (i = 0; i < sh - 1 && !rest; i++)
            rest = bn_bit(i);
        if (half && (rest || (mlo & 1UL))) {
            mlo = (mlo + 1UL) & 0xffffffffUL;
            if (mlo == 0 && ++mhi == 0x200000UL) {      /* 2^53 */
                mhi = 0x100000UL;
                ++sh;
            }
        }
    }
    if (mhi >= 0x100000UL) {            /* normal: m * 2^(sh+bexp) */
        be = (unsigned long) (sh + rd_bexp + 52 + 1023);
        if (sh + rd_bexp + 52 + 1023 >= 2047) {
            w[0] = 0x7ff00000UL;
            goto done;
        }
        w[0] = (unsigned int) ((be << 20) | (mhi & 0xfffffUL));
    }
    else
        w[0] = (unsigned int) mhi;      /* denormal */
    w[1] = (unsigned int) mlo;
done:
    words_dbl(w, &d);
    return d;
}

/* fraction digits after the '.' */
void
getfrac()
{
    while (lastch >= '0' && lastch <= '9') {
        rd_digit(lastch - '0', 1);
        getch();
    }
}

/* exponent after e/E; sets rval from the digits gathered so far */
void
getexp()
{
    int             neg;
    long            e;

    neg = 0;
    if (lastch == '+' || lastch == '-') {
        neg = (lastch == '-');
        getch();
    }
    rd_on = 0;
    getbase(10);
    e = ival;
    if (ival_hi != 0 || e < 0 || e > 9999) {
        error(ERR_FPCON, NULL);
        e = 0;
    }
    rval = rd_value(neg ? -e : e);
    lastst = rconst;
}

/*
 * C99 0x1.8p-3: the digits before the '.' are in ival_hi:ival, lastch is
 * the '.' or the p.  The exponent is required.
 */
static void
gethexfloat()
{
    int             d;

    rd_on = 0;
    rd_exp = 0;
    rd_dropnz = 0;
    rd_hi = (unsigned long) ival_hi & 0xffffffffUL;
    rd_lo = (unsigned long) ival & 0xffffffffUL;
    if (lastch == '.') {
        getch();
        while (isidch(lastch) && (d = radix36(lastch)) >= 0 && d < 16) {
            if (rd_hi & 0xf0000000UL) {
                if (d != 0)
                    rd_dropnz = 1;
            }
            else {
                rd_hi = ((rd_hi << 4) | (rd_lo >> 28)) & 0xffffffffUL;
                rd_lo = ((rd_lo << 4) | (unsigned long) d) & 0xffffffffUL;
                rd_exp -= 4;
            }
            getch();
        }
    }
    if (lastch != 'p' && lastch != 'P') {
        error(ERR_FPCON, NULL);
        rval = rd_value(0L);
        lastst = rconst;
        return;
    }
    getch();
    rd_hex = 1;
    getexp();
    rd_hex = 0;
}

/*
 * Floating-constant suffixes (C99/C23): f/F -> float, l/L -> long double.
 * Amiga maps long double to double; value stays in rval as double.
 */
static void
getfloatsuffix()
{
    rval_float_suffix = 0;
    if (lastch == 'f' || lastch == 'F') {
        rval_float_suffix = 1;
        getch();
    }
    else if (lastch == 'l' || lastch == 'L') {
        rval_float_suffix = 2;
        getch();
    }
}

/*
 * getnumber - get a number from input.
 * 
 * getnumber handles all of the numeric input. it accepts decimal, octal,
 * hexadecimal, binary (0b/0B), and floating point numbers.  Digit
 * separators (') are accepted inside integer digit runs.
 */

void
getnumber()
{
    int             hexf;

    hexf = 0;
    ival_hi = 0;
    rval_float_suffix = 0;
    rd_reset();
    if (lastch != '0')
        getbase(10);
    else {
        getch();
        if (lastch == 'x' || lastch == 'X') {
            getch();
            getbase(16);
            if (lastch == '.' || lastch == 'p' || lastch == 'P') {
                gethexfloat();
                hexf = 1;
            }
        }
        else if (lastch == 'b' || lastch == 'B') {
            getch();
            getbase(2);
        }
        else if (lastch == '.')
            ival = 0;
        else
            getbase(8);
    }

    rd_on = 0;
    if (!hexf && lastch == '.') {
        getch();
        getfrac();  /* add the fractional part */
        rval = rd_value(0L);
        lastst = rconst;
    }
    if (!hexf && (lastch == 'e' || lastch == 'E')) {
        getch();
        getexp();   /* get the exponent */
    }

    /*
     * Floating suffixes first (1.0f / 1e0F / 1.0L).  Then C89/C99 integer
     * suffixes in any order: U/u with L/l or LL/ll.
     */
    if (lastst == rconst) {
        getfloatsuffix();
        ival_unsigned = 0;
    }
    else if (lastst == iconst) {
        int             have_u;
        int             nlong;
        int             more;

        have_u = 0;
        nlong = 0;
        more = 1;
        ival_unsigned = 0;
        while (more) {
            more = 0;
            if (!have_u && (lastch == 'u' || lastch == 'U')) {
                have_u = 1;
                getch();
                more = 1;
            } else if (nlong < 2 && (lastch == 'l' || lastch == 'L')) {
                getch();
                nlong++;
                more = 1;
            }
        }
        ival_unsigned = have_u;
        if (nlong >= 2 || ival_hi != 0)
            lastst = llconst;   /* C99 6.4.4.1: too big for long */
        else if (nlong == 1)
            lastst = lconst;
    } else
        ival_unsigned = 0;
}

void
getdotnumber()
{
    rd_reset();
    rd_on = 0;
    getfrac();      /* add the fractional part */
    rval = rd_value(0L);
    lastst = rconst;

    if (lastch == 'e' || lastch == 'E') {
        getch();
        getexp();   /* get the exponent */
    }
    getfloatsuffix();
    ival_unsigned = 0;
}
 
static char *
charmsg( ch )
    int ch;
{
    char    *ptr, buffer[80];

    strcpy( buffer, "unknown character (" );
    strcat( buffer, itoa(ch));

    for (ptr = buffer; *ptr; ++ptr);

    *ptr++ = ')';
    *ptr++ = ' ';
    *ptr++ = '\'';

    if (ch >= 32)
        *ptr++ = ch;
    else {
        *ptr++ = '^';
        *ptr++ = (ch + '@');
    }
    *ptr++ = '\'';
    *ptr = '\0';
    return( litlate(buffer) );
}

/*
 * getsym - get next symbol from input stream.
 * 
 * getsym is the basic lexical analyzer.  It builds basic tokens out of the
 * characters on the input stream and sets the following global variables:
 * 
 *  lastch:    A look behind buffer. 
 *  lastst:    type of last symbol read.
 *  laststr:   last string constant read. 
 *  lastid:    last identifier read. 
 *  ival:      last integer constant read. 
 *  rval:      last real constant read.
 * 
 * getsym should be called for all your input needs...
 */

static void     attribute_token();

void
getsym()
{
    register int    i, j;
    unsigned char  *loc;
    SYM            *sp;

    ++getsym_calls;
    if (unget_valid) {
        lastst = unget_st;
        ival = unget_ival;
        ival_hi = unget_ival_hi;
        ival_unsigned = unget_ival_unsigned;
        rval_float_suffix = unget_rval_float_suffix;
        rval = unget_rval;
        strcpy(lastid, unget_lastid);
        memcpy(laststr, unget_laststr, (size_t) unget_laststr_len + 1);
        laststr_len = unget_laststr_len;
        unget_valid = 0;
        return;
    }

restart:            /* we come back here after comments */

    while (premode != pr_asm && pp_isspace(lastch))
        getch();

    if (premode == pr_asm && !oneline) {
        if (lastch == -1) {
            lastst = eof;
            return;
        }
        for (i = 0; i < MAX_STRLEN; ++i) {
            if (lastch == '\n' || lastch == -1 || (j = getsch()) == -1)
                break;
            laststr[i] = j;
        }
        laststr[i] = 0;
        laststr_len = i;
        if (lastch == '\n')
            getch();
        else
            error(ERR_SYNTAX, NULL);
        lastst = asmconst;
        return;
    }

    while (pp_isspace(lastch))
        getch();

    if (lastch == -1)
        lastst = eof;
    else if (lastch >= '0' && lastch <= '9')
        getnumber();
    else if (lastch == PP_NOEXP) {      /* a name already expanded once */
        getch();
        getid();
    }
    else if (isidch(lastch)) {
        int             prevst;
        struct pp_hide *hide;   /* of the text the name starts in */

        prevst = lastst;
        hide = lstackptr > 0 ? hidestack[lstackptr - 1] : NULL;
        getid();
        /*
         * In #if/#elif, `defined` is an operator, never a macro name.
         * Force the keyword before macro expand / searchkw.
         */
        if (oneline && lastid[0] == 'd'
            && lastid[1] == 'e' && lastid[2] == 'f'
            && lastid[3] == 'i' && lastid[4] == 'n'
            && lastid[5] == 'e' && lastid[6] == 'd'
            && lastid[7] == '\0') {
            lastst = kw_defined;
            return;
        }
        /*
         * #pragma libcall DOSBase DateStamp ... makes DateStamp a macro
         * for __LIBCALL_DateStamp, but only the function: struct DateStamp
         * is a tag (its own name space) and must stay as written.
         */
        if (!inpreproc && (sp = search(lastid, defsyms.head)) != NULL
            && !((prevst == kw_struct || prevst == kw_union
                  || prevst == kw_enum) && pragma_alias(sp))
            && !pp_hidden(hide, sp)) {
            pp_call_hide = hide;
            i = lstackptr;
            loc = (unsigned char *) prepdefine(sp);
            /* a call that ends in the text around it takes that context */
            if (sp->tp != NULL && lstackptr < i)
                hide = lstackptr > 0 ? hidestack[lstackptr - 1] : NULL;
            if (loc != NULL) {
                if (lstackptr >= LINDEPTH) {
                    error(ERR_DEFINE, NULL);
                    lstackptr = 0;
                    lptr = linstack[lstackptr];
                    lastch = chstack[lstackptr];
                }
                else {
                    linstack[lstackptr] = lptr;
                    hidestack[lstackptr] = pp_hide_add(hide, sp);
                    chstack[lstackptr++] = lastch;
                    lptr = loc;
                    getch();
                    goto restart;
                }
            }
        }
    }
    else
        switch (lastch) {
        case '+':
            getch();
            if (lastch == '+') {
                getch();
                lastst = autoinc;
            }
            else if (lastch == '=') {
                getch();
                lastst = asplus;
            }
            else
                lastst = plus;
            break;
        case '-':
            getch();
            if (lastch == '-') {
                getch();
                lastst = autodec;
            }
            else if (lastch == '=') {
                getch();
                lastst = asminus;
            }
            else if (lastch == '>') {
                getch();
                lastst = pointsto;
            }
            else
                lastst = minus;
            break;
        case '*':
            getch();
            if (lastch == '=') {
                getch();
                lastst = astimes;
            }
            else
                lastst = star;
            break;
        case '/':
            getch();
            if (lastch == '=') {
                getch();
                lastst = asdivide;
            }
            else if (lastch == '*') {
                /*
                 * Block comment.  Default: C89/GCC - first star-slash ends
                 * it (so globs like *.s in comments stay safe).  With
                 * -Wcommentnest (SAS/C COMMENTNEST): slash-star raises
                 * depth, star-slash lowers it.
                 */
                {
                    int             depth;

                    in_comment = TRUE;
                    depth = 1;
                    getch();
                    for (;;) {
                        if (lastch == -1) {
                            error(ERR_SYNTAX, "unterminated comment");
                            in_comment = FALSE;
                            lastst = eof;
                            return;
                        }
                        if (comment_nesting && lastch == '/') {
                            getch();
                            if (lastch == '*') {
                                depth++;
                                getch();
                            }
                        }
                        else if (lastch == '*') {
                            getch();
                            if (lastch == '/') {
                                getch();
                                depth--;
                                if (depth <= 0) {
                                    in_comment = FALSE;
                                    goto restart;
                                }
                            }
                        }
                        else
                            getch();
                    }
                }
            }
            else if (lastch == '/') {
                /*
                 * C99 // line comment (GCC -std=c99 / gnu89+).  Runs to
                 * end of line or EOF; does not nest or span lines here
                 * (backslash line splice is handled earlier by input).
                 */
                while (lastch != '\n' && lastch != -1)
                    getch();
                goto restart;
            }
            else
                lastst = divide;
            break;
        case '^':
            getch();
            if (lastch == '=') {
                getch();
                lastst = aseor;
            }
            else
                lastst = uparrow;
            break;
        case ';':
            getch();
            lastst = semicolon;
            break;
        case ':':
            getch();
            lastst = colon;
            break;
        case '=':
            getch();
            if (lastch == '=') {
                getch();
                lastst = eq;
            }
            else
                lastst = assign;
            break;
        case '>':
            getch();
            if (lastch == '=') {
                getch();
                lastst = geq;
            }
            else if (lastch == '>') {
                getch();
                if (lastch == '=') {
                    getch();
                    lastst = asrshift;
                }
                else
                    lastst = rshift;
            }
            else
                lastst = gt;
            break;
        case '<':
            getch();
            if (lastch == '=') {
                getch();
                lastst = leq;
            }
            else if (lastch == '<') {
                getch();
                if (lastch == '=') {
                    getch();
                    lastst = aslshift;
                }
                else
                    lastst = lshift;
            }
            else
                lastst = lt;
            break;
        case '\'':
            getch();
            ival = getsch();    /* get a string char */
            if (lastch != '\'')
                error(ERR_SYNTAX, NULL);
            else
                getch();
            lastst = cconst;
            break;
        case '\"':
            getch();
            i = 0;
            for (;;) {
                if (lastch == '\"')
                    break;
                if ((j = getsch()) == -1)
                    break;
                if (i < MAX_STRLEN) 
                    laststr[i++] = j;
            }
            laststr[i] = 0;
            laststr_len = i;
            lastst = sconst;
            if (lastch != '\"')
                error(ERR_SYNTAX, NULL);
            else
                getch();
            break;
        case '!':
            getch();
            if (lastch == '=') {
                getch();
                lastst = neq;
            }
            else
                lastst = sym_not;
            break;
        case '%':
            getch();
            if (lastch == '=') {
                getch();
                lastst = asmodop;
            }
            else
                lastst = modop;
            break;
        case '~':
            getch();
            lastst = sym_compl;
            break;
        case '.':
            getch();
            if (lastch >= '0' && lastch <= '9') {
                getdotnumber();
            }
            else if (lastch != '.')
                lastst = dot;
            else {
                getch();
                if (lastch == '.') {
                    getch();
                    lastst = ellipsis;
                }
                else {
                    error(ERR_ILLCHAR, charmsg( lastch ) );
                    goto restart;   /* get a real token */
                }
            }
            break;
        case ',':
            getch();
            lastst = comma;
            break;
        case '&':
            getch();
            if (lastch == '&') {
                lastst = land;
                getch();
            }
            else if (lastch == '=') {
                lastst = asand;
                getch();
            }
            else
                lastst = sym_and;
            break;
        case '|':
            getch();
            if (lastch == '|') {
                lastst = lor;
                getch();
            }
            else if (lastch == '=') {
                lastst = asor;
                getch();
            }
            else
                lastst = sym_or;
            break;
        case '(':
            getch();
            lastst = openpa;
            break;
        case ')':
            getch();
            lastst = closepa;
            break;
        case '[':
            getch();
            lastst = openbr;
            break;
        case ']':
            getch();
            lastst = closebr;
            break;
        case '{':
            getch();
            lastst = begin;
            break;
        case '}':
            getch();
            lastst = end;
            break;
        case '?':
            getch();
            lastst = hook;
            break;
        case '#':
            /* Leftover # after a failed stringize; consume so we do not spin. */
            getch();
            error(ERR_PUNCT, "unexpected #");
            if (fatal)
                return;
            goto restart;
        case '\\':
            /*
             * Line splice.  Under oneline (#if), getch returns -1 at the
             * buffer end instead of reading the next physical line, so
             * treat -1 like newline and use joinch (ignores oneline).
             * Also accept CRLF after the backslash.
             */
            getch();
            if (lastch == '\r')
                getch();
            if (lastch == '\n' || lastch == -1) {
                joinch();
                goto restart;
            }
            error(ERR_ILLCHAR, charmsg( '\\' ) );
            goto restart;
        default:
            /*
             * UTF-8 multi-byte from modern editors: warn and skip so
             * comments/punctuation do not hard-fail on Amiga Latin-1.
             */
            {
                int             n;
                int             lead;

                lead = lastch;
                n = utf8_lead_len(lead);
                if (n > 0) {
                    warn_utf8_if_needed();
                    getch();
                    while (--n > 0 && lastch != '\0' && lastch != -1
                           && (lastch & 0xc0) == 0x80)
                        getch();
                    goto restart;
                }
                /*
                 * Non-UTF-8 high byte (Latin-1 or garbage).  Skip with a
                 * warning rather than ERR_ILLCHAR so a stray 0xFF does not
                 * abort the compile; identifiers stay ASCII.
                 */
                if (lead >= 0x80 && lead <= 0xff) {
                    warn_nonascii_token();
                    getch();
                    goto restart;
                }
            }
            error(ERR_ILLCHAR, charmsg( lastch ) );
            getch();
            goto restart;   /* get a real token */
        }

    if (lastst == id) {
        searchkw();
        /*
         * Not on a preprocessor line: "#define __attribute__(x)" and
         * "#define __extension__" (SAS/C and other compilers' shims) name
         * a macro, and a macro of that name then replaces the built-in.
         */
        if (lastst == id && !inpreproc
            && (strcmp(lastid, "__attribute__") == 0
                || strcmp(lastid, "__attribute") == 0))
            attribute_token();
        /* GCC __extension__ only silences -pedantic: no token at all */
        else if (lastst == id && !inpreproc
                 && strcmp(lastid, "__extension__") == 0)
            getsym();
        /* C99 _Pragma("..."): none of GCC's pragmas means anything here */
        else if (lastst == id && !inpreproc && strcmp(lastid, "_Pragma") == 0) {
            getsym();
            if (lastst == openpa)
                getsym();
            if (lastst == sconst)
                getsym();
            else
                error(ERR_SYNTAX, "_Pragma needs a string literal");
            if (lastst == closepa)
                getsym();
            else
                error(ERR_PUNCT, NULL);
        }
        /* C99 6.4.2.2: the name of the function being compiled */
        else if (lastst == id && in_function && lastfunc != NULL && !inpreproc
                 && (strcmp(lastid, "__func__") == 0
                     || strcmp(lastid, "__FUNCTION__") == 0
                     || strcmp(lastid, "__PRETTY_FUNCTION__") == 0)) {
            strcpy(laststr, lastfunc->name);
            laststr_len = (int) strlen(laststr);
            lastst = sconst;
        }
    }
}

/*
 * GCC __attribute__((list)): consumed here, in the scanner, so it is
 * accepted wherever the SAS/C keyword it stands for is.  chip, far, near
 * and fast (also __chip__ etc.) and section("...chip...") become the
 * __chip / __far / __near / __fast token; every other attribute (aligned,
 * packed, unused, noreturn, ...) has no effect and the next real token is
 * returned instead.
 */
static int
attr_kw(name)
    char           *name;
{
    if (strcmp(name, "chip") == 0 || strcmp(name, "__chip__") == 0
        || strcmp(name, "__chip") == 0)
        return (int) kw_chip;
    if (strcmp(name, "far") == 0 || strcmp(name, "__far__") == 0
        || strcmp(name, "__far") == 0)
        return (int) kw_far;
    if (strcmp(name, "near") == 0 || strcmp(name, "__near__") == 0
        || strcmp(name, "__near") == 0)
        return (int) kw_near;
    if (strcmp(name, "fast") == 0 || strcmp(name, "__fast__") == 0
        || strcmp(name, "__fast") == 0)
        return (int) kw_fast;
    return 0;
}

/* does a section("...") name ask for chip memory (.datachip, chip_data)? */
static int
attr_chip_section(s)
    char           *s;
{
    for (; *s != '\0'; s++)
        if ((s[0] == 'c' || s[0] == 'C') && (s[1] == 'h' || s[1] == 'H')
            && (s[2] == 'i' || s[2] == 'I') && (s[3] == 'p' || s[3] == 'P'))
            return 1;
    return 0;
}

static void
attribute_token()
{
    int             kw, k, depth, top;
    char            name[40];

    kw = 0;
    getsym();
    if (lastst != openpa) {
        error(ERR_PUNCT, "( expected after __attribute__");
        return;
    }
    getsym();
    if (lastst != openpa) {
        error(ERR_PUNCT, "(( expected after __attribute__");
        return;
    }
    getsym();
    depth = 2;
    while (depth > 0 && lastst != eof) {
        top = depth == 2;
        if (lastst == openpa)
            depth++;
        else if (lastst == closepa)
            depth--;
        else if (top && lastst != comma) {
            /* an attribute name (an identifier or a keyword spelling) */
            strncpy(name, lastid, sizeof name - 1);
            name[sizeof name - 1] = '\0';
            k = attr_kw(name);
            if (k != 0 && kw == 0)
                kw = k;
            if (strcmp(name, "section") == 0
                || strcmp(name, "__section__") == 0) {
                getsym();
                if (lastst == openpa) {
                    getsym();
                    if (lastst == sconst && attr_chip_section(laststr)
                        && kw == 0)
                        kw = (int) kw_chip;
                    while (lastst != closepa && lastst != eof)
                        getsym();
                }
                else
                    continue;   /* look at this token again */
            }
        }
        if (depth > 0)
            getsym();
    }
    if (kw != 0) {
        lastst = (enum e_sym) kw;   /* the )) read as __chip etc. */
        return;
    }
    getsym();                   /* nothing to keep: the next real token */
}

void
needpunc(p)
    int             p;  /* enum e_sym -- int, not enum (ac-self ABI) */
{
    if (lastst == p)
        getsym();
    else {
        error(ERR_PUNCT, NULL);
    }
}

/*
 * -E: preprocess only.  Print the token stream getsym() produces (macros
 * expanded, directives consumed), one output line per source line, with
 * '# n "file"' markers when the file changes or lines are skipped.
 * Pragmas are consumed by the preprocessor and do not appear.
 */
static void
pp_str(FILE *fp, const char *s, int len, int q)
{
    int             i, c;

    putc(q, fp);
    for (i = 0; i < len; i++) {
        c = (unsigned char) s[i];
        if (c == q || c == '\\')
            fprintf(fp, "\\%c", c);
        else if (c == '\n')
            fputs("\\n", fp);
        else if (c == '\t')
            fputs("\\t", fp);
        else if (c < 32 || c >= 127)
            fprintf(fp, "\\%03o", c);
        else
            putc(c, fp);
    }
    putc(q, fp);
}

void
pp_dump(FILE *fp)
{
    static const char *const punct[] = {
        "&", "&=", "/=", "^=", "<<=", 0, "-=", "%=",
        "|=", "+=", ">>=", "=", "*=", "--", "++", "{",
        0, "]", ")", ":", ",", "~", "/", ".", "}",
        "...", "==", ">=", ">", "?", 0, 0, "&&", 0, 0, "<=", "||",
        "<<", "<", "^", "-", "%", "!=", "!", "[", "(", "|", "+",
        "->", 0, ">>", 0, ";", "*", "^"
    };
    char           *file = NULL;
    int             line = 0, col = 0;
    char            c;

    while (lastst != eof) {
        if (curfile != file || lineno < line || lineno > line + 8) {
            if (col)
                putc('\n', fp);
            fprintf(fp, "# %d \"%s\"\n", lineno, curfile ? curfile : "");
            file = curfile;
            line = lineno;
            col = 0;
        }
        while (line < lineno) {
            putc('\n', fp);
            line++;
            col = 0;
        }
        if (col)
            putc(' ', fp);
        col = 1;
        switch (lastst) {
        case iconst:
        case lconst:
            fprintf(fp, ival_unsigned ? "%luU" : "%ld", ival);
            if (lastst == lconst)
                putc('L', fp);
            break;
        case llconst:
            if (ival_hi == 0 && ival >= 0)
                fprintf(fp, "%ldLL", ival);
            else
                fprintf(fp, "0x%08lx%08lxLL",
                        (unsigned long) ival_hi, (unsigned long) ival);
            break;
        case cconst:
            c = (char) ival;
            pp_str(fp, &c, 1, '\'');
            break;
        case sconst:
            pp_str(fp, laststr, laststr_len, '"');
            break;
        case rconst:
            fprintf(fp, "%.17g", rval);
            if (rval_float_suffix == 1)
                putc('f', fp);
            else if (rval_float_suffix == 2)
                putc('L', fp);
            break;
        case asmconst:
            fputs(laststr, fp);
            break;
        default:
            if ((int) lastst < (int) (sizeof(punct) / sizeof(punct[0]))
                && punct[lastst] != 0)
                fputs(punct[lastst], fp);
            else
                fputs(lastid, fp);
            break;
        }
        getsym();
    }
    if (col)
        putc('\n', fp);
}
