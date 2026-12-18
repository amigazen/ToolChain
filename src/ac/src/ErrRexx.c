/*
 * ErrRexx.c - ERRORREXX for the AmigaOS build of AC.
 *
 * With ERRORREXX (also spelt ERRREXX, as in SAS/C) AC sends its diagnostics
 * to a message browser: acmsg, AC's own (github/TCC/src/acmsg), or SAS/C's
 * scmsg if that is what is installed.  The browser collects the messages of
 * a build, shows them in a window, and drives the user's editor to the file
 * and line of each one over ARexx; other programs can query it through its
 * SC_SCMSG port (commands file, line, text, next, prev, ...).  acmsg serves
 * the same port and commands as scmsg, so anything that integrates with
 * SAS/C that way works with AC unchanged: editors, IDEs and debuggers with
 * an scmsg configuration, and the scripts that ship with them (for example
 * TurboText's ttx2_sasc).
 *
 * Protocol.  The compiler end of the protocol is not described in the SAS/C
 * manuals.  scmsg.guide documents the two commands the compiler sends to
 * the SC_SCMSG port, both as ARexx command messages (rm_Action RXCOMM) with
 * the command line in ARG0:
 *
 *   newbld "<compunit>"
 *       A build of the compilation unit (the .c file) starts: the browser
 *       deletes the messages it holds for that unit.  With its autoedit
 *       option it also invokes the editor for the next new message.
 *
 *   newmsg "<compunit>" "<file>" <line> 0 "" 0 <class> <errnum> <text>
 *       Adds a message.  file is the file the message is about (the unit
 *       itself or an included header), class is Error or Warning, and
 *       text runs to the end of the line.  The `0 "" 0' are the (unused)
 *       column, alternate file and alternate line; they must be present
 *       exactly so.  The browser wants complete path names, so the unit
 *       and file names are made absolute here (assigns such as include:
 *       are resolved).
 *
 * The message number sent is AC's own: the number of AC's error class plus
 * one (see errrexx_message in ErrRexx.h), or 0, which is shown as no
 * number, for a diagnostic with no class.  They are not SAS/C numbers.
 *
 * The browser is started when the first message is to be sent and it is
 * not running yet (as the SAS/C compiler does): acmsg from AC's own
 * directory (PROGDIR:), C: or the command path, else scmsg from SC:C or C:.
 * A compile without diagnostics never starts it.  If no browser can be
 * reached, AC says so once and carries on with console output only:
 * ERRORREXX is an addition to the console messages, never a replacement
 * (SAS/C behaves the same, ERRORCONSOLE being on by default).
 *
 * The code uses the NDK/SAS/C proto headers directly and no ac.lib or
 * amiga.lib functions, so it builds with SAS/C, and with AC itself.
 * Only AmigaOS 2.0 (V36) and later is supported, as scmsg itself.
 */

#include <exec/types.h>
#include <exec/nodes.h>
#include <exec/ports.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <utility/tagitem.h>
#include <rexx/rxslib.h>
#include <rexx/storage.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/rexxsyslib.h>

#include <stdio.h>
#include <stdlib.h>

#include "ErrRexx.h"

#define SCMSG_PORT      "SC_SCMSG"  /* port of acmsg and of scmsg */
#define REPLY_PORT      "AC_ERRORREXX"

#define PATH_MAX_LEN    512         /* absolute path of a file */
#define CMD_MAX_LEN     2048        /* one command line for scmsg */
#define TEXT_MAX_LEN    600         /* longest message text sent */
#define START_TRIES     50          /* 50 * 1/10 s for scmsg to appear */

struct RxsLib  *RexxSysBase = NULL; /* used by the rexxsyslib pragmas */

static int      rx_on = 0;          /* ERRORREXX was asked for */
static int      rx_dead = 0;        /* gave up: scmsg or ARexx unusable */
static int      rx_ready = 0;       /* library open, reply port made */
static int      rx_bld_sent = 0;    /* newbld sent since scmsg was found */
static struct MsgPort *rx_port = NULL;

static char     rx_unit[PATH_MAX_LEN];      /* absolute name of the unit */
static char     rx_cache_in[PATH_MAX_LEN];  /* last file name resolved ... */
static char     rx_cache_out[PATH_MAX_LEN]; /* ... and its absolute name */
static char     rx_cmd[CMD_MAX_LEN];        /* command line being built */
static long     rx_cmd_len = 0;

/* ------------------------------------------------------------------ */
/* small string helpers (no C library dependence)                      */
/* ------------------------------------------------------------------ */

static long
rx_strlen(char *s)
{
    long            n;

    n = 0;
    while (s[n] != '\0')
        n++;
    return n;
}

static int
rx_streq(char *a, char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* Copy src to dst (size bytes), truncating. */
static void
rx_strcpy(char *dst, char *src, long size)
{
    long            i;

    i = 0;
    while (src[i] != '\0' && i < size - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int
rx_has_colon(char *s)
{
    while (*s != '\0') {
        if (*s == ':')
            return 1;
        s++;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* command line builder                                                */
/* ------------------------------------------------------------------ */

static void
cmd_reset(void)
{
    rx_cmd_len = 0;
    rx_cmd[0] = '\0';
}

static void
cmd_putc(int c)
{
    if (rx_cmd_len < CMD_MAX_LEN - 1) {
        rx_cmd[rx_cmd_len++] = (char) c;
        rx_cmd[rx_cmd_len] = '\0';
    }
}

static void
cmd_puts(char *s)
{
    while (*s != '\0')
        cmd_putc(*s++);
}

static void
cmd_putnum(long n)
{
    char            digits[16];
    int             i;

    if (n < 0)
        n = 0;
    i = 0;
    do {
        digits[i++] = (char) ('0' + (int) (n % 10));
        n = n / 10;
    } while (n > 0 && i < 15);
    while (i > 0)
        cmd_putc(digits[--i]);
}

/* A double-quoted argument; a quote inside the name becomes an apostrophe. */
static void
cmd_putquoted(char *s)
{
    cmd_putc('"');
    while (*s != '\0') {
        cmd_putc(*s == '"' ? '\'' : *s);
        s++;
    }
    cmd_putc('"');
}

/*
 * The message text: control characters (a message is one line) become
 * spaces, trailing blanks go, and an overlong text is cut.
 */
static void
cmd_puttext(char *s)
{
    long            start;
    long            n;
    int             c;

    start = rx_cmd_len;
    n = 0;
    while (*s != '\0' && n < TEXT_MAX_LEN) {
        c = (unsigned char) *s++;
        if (c < ' ' || c == 127)
            c = ' ';
        cmd_putc(c);
        n++;
    }
    while (rx_cmd_len > start && rx_cmd[rx_cmd_len - 1] == ' ') {
        rx_cmd_len--;
        rx_cmd[rx_cmd_len] = '\0';
    }
}

/* ------------------------------------------------------------------ */
/* dos.library helpers                                                 */
/* ------------------------------------------------------------------ */

/*
 * Lock with "Please insert volume" requesters switched off: a file or
 * assign that does not exist must not stop the compiler.
 */
static BPTR
rx_lock(char *name)
{
    struct Process *me;
    APTR            oldwin;
    BPTR            lock;
    int             isproc;

    me = (struct Process *) FindTask(NULL);
    isproc = (me->pr_Task.tc_Node.ln_Type == NT_PROCESS);
    oldwin = NULL;
    if (isproc) {
        oldwin = me->pr_WindowPtr;
        me->pr_WindowPtr = (APTR) -1L;
    }
    lock = Lock((UBYTE *) name, ACCESS_READ);
    if (isproc)
        me->pr_WindowPtr = oldwin;
    return lock;
}

static int
rx_exists(char *name)
{
    BPTR            lock;

    lock = rx_lock(name);
    if (lock == 0)
        return 0;
    UnLock(lock);
    return 1;
}

/*
 * The absolute name of a file, as scmsg wants it.  An existing file gives
 * its true path (NameFromLock resolves assigns and relative names); a name
 * that cannot be locked is made absolute against the current directory, or
 * taken as it is if it already names a volume or assign.
 */
static void
rx_fullpath(char *name, char *buf, long size)
{
    BPTR            lock;
    int             ok;

    buf[0] = '\0';
    ok = 0;
    lock = rx_lock(name);
    if (lock != 0) {
        if (NameFromLock(lock, (UBYTE *) buf, size))
            ok = 1;
        UnLock(lock);
    }
    if (ok)
        return;
    buf[0] = '\0';
    if (rx_has_colon(name)) {
        rx_strcpy(buf, name, size);
        return;
    }
    lock = rx_lock("");
    if (lock != 0) {
        if (!NameFromLock(lock, (UBYTE *) buf, size))
            buf[0] = '\0';
        UnLock(lock);
    }
    if (buf[0] == '\0')
        rx_strcpy(buf, name, size);
    else
        AddPart((UBYTE *) buf, (UBYTE *) name, (ULONG) size);
}

/* rx_fullpath() for the file of a message, remembering the last answer. */
static char *
rx_resolve(char *file)
{
    if (rx_strlen(file) >= PATH_MAX_LEN) {
        rx_strcpy(rx_cache_out, file, PATH_MAX_LEN);
        rx_cache_in[0] = '\0';
        return rx_cache_out;
    }
    if (rx_cache_in[0] == '\0' || !rx_streq(rx_cache_in, file)) {
        rx_fullpath(file, rx_cache_out, PATH_MAX_LEN);
        rx_strcpy(rx_cache_in, file, PATH_MAX_LEN);
    }
    return rx_cache_out;
}

/* ------------------------------------------------------------------ */
/* ARexx                                                               */
/* ------------------------------------------------------------------ */

static void
rx_fail(char *why)
{
    rx_dead = 1;
    fputs("AC: warning: ERRORREXX disabled: ", stdout);
    fputs(why, stdout);
    fputs("\n", stdout);
}

/* Open rexxsyslib.library and make the private reply port. */
static int
rx_open(void)
{
    if (rx_ready)
        return 1;
    RexxSysBase = (struct RxsLib *) OpenLibrary((UBYTE *) RXSNAME, 0L);
    if (RexxSysBase == NULL)
        return 0;
    rx_port = CreateMsgPort();
    if (rx_port == NULL) {
        CloseLibrary((struct Library *) RexxSysBase);
        RexxSysBase = NULL;
        return 0;
    }
    /*
     * CreateRexxMsg() takes the host name from the port name, so the
     * port has one.  It is not added to the system: nothing can find it,
     * the browser is simply handed the reply address.
     */
    rx_port->mp_Node.ln_Name = (char *) REPLY_PORT;
    rx_ready = 1;
    atexit(errrexx_end);
    return 1;
}

static int
rx_browser_running(void)
{
    struct MsgPort *p;

    Forbid();
    p = FindPort((UBYTE *) SCMSG_PORT);
    Permit();
    return p != NULL;
}

/*
 * Send the command line cmd to scmsg and wait for the reply.  Returns 0
 * when scmsg is not there (the command was not sent).  The return code of
 * scmsg is not looked at: a message it dislikes must not stop a compile.
 */
static int
rx_send(char *cmd)
{
    struct RexxMsg *rm;
    struct MsgPort *target;
    struct Message *m;
    UBYTE          *arg;
    int             sent;
    int             done;

    arg = CreateArgstring((UBYTE *) cmd, (ULONG) rx_strlen(cmd));
    if (arg == NULL)
        return 0;
    rm = CreateRexxMsg(rx_port, (UBYTE *) "rexx", (UBYTE *) REPLY_PORT);
    if (rm == NULL) {
        DeleteArgstring(arg);
        return 0;
    }
    rm->rm_Action = RXCOMM | RXFF_STRING;
    rm->rm_Args[0] = (STRPTR) arg;

    sent = 0;
    Forbid();                       /* scmsg may quit between Find and Put */
    target = FindPort((UBYTE *) SCMSG_PORT);
    if (target != NULL) {
        PutMsg(target, (struct Message *) rm);
        sent = 1;
    }
    Permit();

    if (sent) {
        done = 0;
        while (!done) {
            WaitPort(rx_port);
            while ((m = GetMsg(rx_port)) != NULL) {
                if (m == (struct Message *) rm)
                    done = 1;
                else {
                    /* Not our reply: nobody should send here; refuse. */
                    ((struct RexxMsg *) m)->rm_Result1 = 20;
                    ((struct RexxMsg *) m)->rm_Result2 = 0;
                    ReplyMsg(m);
                }
            }
        }
    }
    DeleteArgstring(arg);
    DeleteRexxMsg(rm);
    return sent;
}

/*
 * Run an asynchronous command with NIL: for input and output (scmsg opens
 * its own window), then wait for the SC_SCMSG port to appear.
 */
static int
rx_launch(char *command)
{
    BPTR            in;
    BPTR            out;
    struct TagItem  tags[4];
    LONG            rc;
    int             i;

    in = Open((UBYTE *) "NIL:", MODE_OLDFILE);
    out = Open((UBYTE *) "NIL:", MODE_NEWFILE);
    if (in == 0 || out == 0) {
        if (in != 0)
            Close(in);
        if (out != 0)
            Close(out);
        return 0;
    }
    tags[0].ti_Tag = SYS_Input;
    tags[0].ti_Data = (ULONG) in;
    tags[1].ti_Tag = SYS_Output;
    tags[1].ti_Data = (ULONG) out;
    tags[2].ti_Tag = SYS_Asynch;
    tags[2].ti_Data = (ULONG) TRUE;
    tags[3].ti_Tag = TAG_DONE;
    tags[3].ti_Data = 0;
    rc = SystemTagList((UBYTE *) command, tags);
    if (rc == -1) {
        /* Not started: the streams are still ours to close. */
        Close(in);
        Close(out);
        return 0;
    }
    for (i = 0; i < START_TRIES; i++) {
        if (rx_browser_running())
            return 1;
        Delay(5L);
    }
    return 0;
}

/*
 * Find the browser running, or start it.  acmsg is preferred, from the
 * directory AC was started from, then C:; SAS/C's scmsg is the fallback;
 * if none of those files exists the command path is tried for acmsg.
 * Returns 0 if no browser can be reached.
 */
static int
rx_start_browser(void)
{
    char           *command;

    if (rx_browser_running())
        return 1;
    if (rx_exists("PROGDIR:acmsg"))
        command = "PROGDIR:acmsg";
    else if (rx_exists("C:acmsg"))
        command = "C:acmsg";
    else if (rx_exists("SC:C/SCMSG"))
        command = "SC:C/SCMSG";
    else if (rx_exists("C:SCMSG"))
        command = "C:SCMSG";
    else
        command = "acmsg";          /* whatever the command path finds */
    return rx_launch(command);
}

/* newbld "<unit>": clear the unit's old messages. */
static void
rx_newbld(void)
{
    cmd_reset();
    cmd_puts("newbld ");
    cmd_putquoted(rx_unit);
    if (rx_send(rx_cmd))
        rx_bld_sent = 1;
}

/* newmsg "<unit>" "<file>" <line> 0 "" 0 <class> <errnum> <text> */
static int
rx_newmsg(int is_error, long errnum, char *file, int line, char *text)
{
    cmd_reset();
    cmd_puts("newmsg ");
    cmd_putquoted(rx_unit);
    cmd_putc(' ');
    cmd_putquoted(rx_resolve(file));
    cmd_putc(' ');
    cmd_putnum(line < 1 ? 1L : (long) line);
    cmd_puts(" 0 \"\" 0 ");
    cmd_puts(is_error ? "Error" : "Warning");
    cmd_putc(' ');
    cmd_putnum(errnum);
    cmd_putc(' ');
    cmd_puttext(text);
    return rx_send(rx_cmd);
}

/* ------------------------------------------------------------------ */
/* the interface in ErrRexx.h                                          */
/* ------------------------------------------------------------------ */

void
errrexx_set(int on)
{
    rx_on = on;
}

int
errrexx_active(void)
{
    return rx_on && !rx_dead;
}

void
errrexx_begin(char *primary)
{
    if (!errrexx_active())
        return;
    rx_bld_sent = 0;
    rx_cache_in[0] = '\0';
    rx_fullpath(primary, rx_unit, PATH_MAX_LEN);
    if (!rx_open()) {
        rx_fail("can't open rexxsyslib.library");
        return;
    }
    /*
     * Only clear a browser that is already running.  Starting one here
     * would open an empty window on every clean compile: scmsg is started
     * by the first message instead (errrexx_message).
     */
    if (rx_browser_running())
        rx_newbld();
}

void
errrexx_message(int is_error, long errnum, char *file, int line, char *text)
{
    if (!errrexx_active())
        return;
    if (file == NULL)
        file = "";
    if (text == NULL)
        text = "";
    if (!rx_open()) {
        rx_fail("can't open rexxsyslib.library");
        return;
    }
    if (rx_unit[0] == '\0')
        rx_fullpath(file, rx_unit, PATH_MAX_LEN);

    if (!rx_browser_running()) {
        if (!rx_start_browser()) {
            rx_fail("can't start acmsg (or scmsg)");
            return;
        }
        rx_bld_sent = 0;
    }
    if (!rx_bld_sent)
        rx_newbld();
    if (rx_newmsg(is_error, errnum, file, line, text))
        return;

    /* scmsg quit between the check and the send: start it once more. */
    if (!rx_start_browser()) {
        rx_fail("the message browser went away and can't be restarted");
        return;
    }
    rx_newbld();
    if (!rx_newmsg(is_error, errnum, file, line, text))
        rx_fail("can't send to the SC_SCMSG port");
}

void
errrexx_end(void)
{
    if (rx_port != NULL) {
        DeleteMsgPort(rx_port);
        rx_port = NULL;
    }
    if (RexxSysBase != NULL) {
        CloseLibrary((struct Library *) RexxSysBase);
        RexxSysBase = NULL;
    }
    rx_ready = 0;
}
