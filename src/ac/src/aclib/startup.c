/*
 * aclib/startup.c - ac.lib program start-up (C part of c.o's entry).
 *
 * Opens dos.library, takes the Workbench message or splits the CLI
 * line into argc/argv, then exit(main(argc, argv)).  Like SAS/C's c.o,
 * a Workbench start passes argc 0 and argv = the WBStartup message.
 * Needs nothing else from ac.lib: stdio and malloc start when used.
 */
#include "aclib.h"
#include <stdlib.h>

struct Library *SysBase;
struct Library *DOSBase;
void *_WBenchMsg;

int main(int argc, char **argv);

static char *arg_mem;               /* argv and the argument text */
static unsigned long arg_size;

/* Length of a BCPL string at a BPTR, and its first character. */
static char *bstr(long bp, int *len)
{
    unsigned char *s;

    s = (unsigned char *) (bp << 2);
    *len = s[0];
    return (char *) s + 1;
}

/*
 * Split the AmigaDOS argument line: blanks separate words, "..." quotes
 * one, and inside quotes *" *N *E and ** stand for " newline escape *.
 */
/* the counting pass (out NULL) must not store: address 0-4 holds SysBase */
#define PUT(c) do { if (out != NULL) *out++ = (char) (c); } while (0)

static int split_args(char *line, long len, char *out, char **argv)
{
    int             argc;
    char           *end;

    argc = 1;
    end = line + len;
    for (;;) {
        while (line < end && (*line == ' ' || *line == '\t'))
            line++;
        if (line >= end || *line == '\n' || *line == '\0')
            break;
        if (argv != NULL)
            argv[argc] = out;
        argc++;
        if (*line == '"') {
            line++;
            while (line < end && *line != '"' && *line != '\n') {
                if (*line == '*' && line + 1 < end) {
                    line++;
                    if (*line == 'N' || *line == 'n')
                        PUT('\n');
                    else if (*line == 'E' || *line == 'e')
                        PUT(27);
                    else
                        PUT(*line);
                    line++;
                }
                else {
                    PUT(*line);
                    line++;
                }
            }
            if (line < end && *line == '"')
                line++;
        }
        else
            while (line < end && *line != ' ' && *line != '\t'
                   && *line != '\n' && *line != '\0') {
                PUT(*line);
                line++;
            }
        PUT('\0');
    }
    return argc;
}

int __ac_start(char *line, long len)
{
    char           *proc, *name, *text, **argv;
    long            cli;
    int             argc, nlen;

    SysBase = *(struct Library **) 4L;
    DOSBase = OpenLibrary("dos.library", 33L);
    if (DOSBase == NULL)
        return 20;
    proc = (char *) FindTask(NULL);
    cli = *(long *) (proc + PR_CLI);
    if (cli == 0) {
        WaitPort(proc + PR_MSGPORT);
        _WBenchMsg = GetMsg(proc + PR_MSGPORT);
        exit(main(0, (char **) _WBenchMsg));
    }
    name = bstr(*(long *) ((cli << 2) + CLI_COMMANDNAME), &nlen);
    argc = split_args(line, len, NULL, NULL);
    arg_size = (argc + 1) * sizeof(char *) + nlen + 1 + len + 1;
    arg_mem = (char *) AllocMem(arg_size, 0L);
    if (arg_mem == NULL)
        exit(20);
    argv = (char **) arg_mem;
    text = arg_mem + (argc + 1) * sizeof(char *);
    argv[0] = text + len + 1;
    CopyMem(name, argv[0], (unsigned long) nlen);
    argv[0][nlen] = '\0';
    split_args(line, len, text, argv);
    argv[argc] = NULL;
    exit(main(argc, argv));
    return 0;
}

/* exit() ends here, after the atexit functions and stdio. */
void __ac_final(int rc)
{
    if (arg_mem != NULL)
        FreeMem(arg_mem, arg_size);
    if (_WBenchMsg != NULL) {
        CloseLibrary(DOSBase);
        Forbid();
        ReplyMsg(_WBenchMsg);
        __ac_unwind(rc);
    }
    CloseLibrary(DOSBase);
    __ac_unwind(rc);
}
