/*
 * Link.c - AC LINK: compile, assemble and link in one command.
 *
 *   AC LINK hello.c                     -> hello   (ac.lib runtime)
 *   AC LINK -cclib -o tool a.c b.c x.o  -> tool    (cclib.library runtime)
 *   cc -o hello hello.c                 (cc front end: links unless -c/-E)
 *
 * After every C file is compiled to .s, each .s is assembled with A68k
 * and the objects are linked with ALink:
 *
 *   ac.lib (default):  FROM AC:lib/c.o  objects  TO prog
 *                      LIB  user libs  AC:lib/ma.lib  AC:lib/ac.lib
 *                           AC:lib/amiga.lib
 *   -cclib:            FROM AC:lib/cc.o objects  TO prog
 *                      LIB  user libs  AC:lib/ma.lib  AC:lib/cclib.lib
 *                           AC:lib/amiga.lib
 *
 * ma.lib and amiga.lib are used only when present.  Inputs ending .o or
 * .lib go straight to the linker; .s and .asm inputs are assembled only.
 * The .s files AC writes are deleted once assembled.
 *
 * Tools and libraries: AmigaOS runs A68k and ALink from the path (AC:C
 * in a standard install) and takes libraries from AC:lib/.  The host
 * build reads AC_LIBDIR, AC_A68K and AC_ALINK, else the paths given at
 * build time (AC_DEF_LIBDIR, AC_DEF_A68K, AC_DEF_ALINK).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_posix.h"

#if !defined(AC_HOST_POSIX)
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <utility/tagitem.h>
#include <proto/dos.h>
#endif

#ifndef AC_DIAG_STREAM
#define AC_DIAG_STREAM stderr
#endif

#ifndef AC_DEF_LIBDIR
#define AC_DEF_LIBDIR "AC:lib/"
#endif
#ifndef AC_DEF_A68K
#define AC_DEF_A68K "A68k"
#endif
#ifndef AC_DEF_ALINK
#define AC_DEF_ALINK "ALink"
#endif

#ifdef AC_HOST_POSIX
#define LINK_FAIL 1
#else
#define LINK_FAIL 20
#endif

#define LINK_MAXFILES 128
#define LINK_CMDMAX   4096

int             link_mode;      /* LINK / -link, or cc without -c */
int             link_cclib;     /* -cclib: cclib.library runtime */

/*
 * The tables live on the heap, allocated on first use: as static data
 * they would add 6K to the compiler's near data, which SAS/C limits to
 * 64K (slink Error 504 on __StackPtr).
 */
struct link_state {
    char           *asm_[LINK_MAXFILES];    /* .s to assemble */
    int             asm_temp[LINK_MAXFILES];    /* AC wrote it: delete */
    int             nasm;
    char           *obj[LINK_MAXFILES]; /* objects, in order */
    int             nobj;
    char           *lib[LINK_MAXFILES]; /* user libraries */
    int             nlib;
    char            prog[AC_PATHMAX];
    char            libdir[AC_PATHMAX];
    char            cmd[LINK_CMDMAX];
};

static struct link_state *ls;

#define link_asm        (ls->asm_)
#define link_asm_temp   (ls->asm_temp)
#define link_nasm       (ls->nasm)
#define link_obj        (ls->obj)
#define link_nobj       (ls->nobj)
#define link_lib        (ls->lib)
#define link_nlib       (ls->nlib)
#define link_prog       (ls->prog)
#define link_cmd        (ls->cmd)

extern char    *progname;

static void
link_init(void)
{
    if (ls != NULL)
        return;
    ls = (struct link_state *) calloc(1, sizeof(struct link_state));
    if (ls == NULL) {
        fprintf(AC_DIAG_STREAM, "%s: out of memory\n", progname);
        exit(LINK_FAIL);
    }
}

static char    *
link_strdup(s)
    char           *s;
{
    char           *p;

    p = (char *) malloc(strlen(s) + 1);
    if (p == NULL) {
        fprintf(AC_DIAG_STREAM, "%s: out of memory\n", progname);
        exit(LINK_FAIL);
    }
    strcpy(p, s);
    return p;
}

static int
link_has_ext(name, ext)
    char           *name;
    char           *ext;
{
    size_t          n, e;
    size_t          i;
    int             a, b;

    n = strlen(name);
    e = strlen(ext);
    if (n <= e)
        return 0;
    for (i = 0; i < e; i++) {
        a = name[n - e + i];
        b = ext[i];
        if (a >= 'A' && a <= 'Z')
            a += 'a' - 'A';
        if (a != b)
            return 0;
    }
    return 1;
}

/* name with its extension (after the last '.' of the last path part) replaced */
static char    *
link_swap_ext(name, ext)
    char           *name;
    char           *ext;
{
    char           *p;
    char           *dot;
    char           *s;

    p = (char *) malloc(strlen(name) + strlen(ext) + 1);
    if (p == NULL) {
        fprintf(AC_DIAG_STREAM, "%s: out of memory\n", progname);
        exit(LINK_FAIL);
    }
    strcpy(p, name);
    dot = NULL;
    for (s = p; *s; s++) {
        if (*s == '.')
            dot = s;
        else if (*s == '/' || *s == ':')
            dot = NULL;
    }
    if (dot != NULL)
        *dot = '\0';
    strcat(p, ext);
    return p;
}

static void
link_too_many(name)
    char           *name;
{
    fprintf(AC_DIAG_STREAM, "%s: too many files to link (max %d): %s\n",
            progname, LINK_MAXFILES, name);
    exit(LINK_FAIL);
}

/* A .s file to assemble; temp: AC wrote it, so delete it afterwards. */
int
link_add_asm(name, temp)
    char           *name;
    int             temp;
{
    link_init();
    if (link_nasm >= LINK_MAXFILES || link_nobj >= LINK_MAXFILES)
        link_too_many(name);
    link_asm[link_nasm] = link_strdup(name);
    link_asm_temp[link_nasm] = temp;
    link_nasm++;
    /* Object slot now, so objects keep command-line order. */
    link_obj[link_nobj++] = link_swap_ext(name, ".o");
    return 1;
}

/*
 * An input file for the link.  Returns 1 when it is not C source (the
 * caller then does not compile it).
 */
int
link_input(name)
    char           *name;
{
    link_init();
    if (link_has_ext(name, ".o") || link_has_ext(name, ".obj")) {
        if (link_nobj >= LINK_MAXFILES)
            link_too_many(name);
        link_obj[link_nobj++] = link_strdup(name);
        return 1;
    }
    if (link_has_ext(name, ".lib") || link_has_ext(name, ".a")) {
        if (link_nlib >= LINK_MAXFILES)
            link_too_many(name);
        link_lib[link_nlib++] = link_strdup(name);
        return 1;
    }
    if (link_has_ext(name, ".s") || link_has_ext(name, ".asm")) {
        link_add_asm(name, 0);
        return 1;
    }
    return 0;
}

/* -lNAME (cc): NAME.lib from the library directory */
void
link_add_libname(name)
    char           *name;
{
    char            buf[AC_PATHMAX];
    link_init();

    if (strlen(name) + 5 >= sizeof(buf))
        return;
    strcpy(buf, name);
    strcat(buf, ".lib");
    if (link_nlib >= LINK_MAXFILES)
        link_too_many(name);
    /* Marked with a leading '\001': resolved against the libdir later. */
    link_lib[link_nlib] = (char *) malloc(strlen(buf) + 2);
    if (link_lib[link_nlib] == NULL)
        link_too_many(name);
    link_lib[link_nlib][0] = '\001';
    strcpy(link_lib[link_nlib] + 1, buf);
    link_nlib++;
}

/* The program name: -o, else the first input without its extension. */
void
link_set_output(name)
    char           *name;
{
    link_init();
    if (name == NULL || name[0] == '\0')
        return;
    if (strlen(name) >= sizeof(link_prog))
        return;
    strcpy(link_prog, name);
}

void
link_default_output(name)
    char           *name;
{
    char           *p;
    link_init();

    if (link_prog[0] != '\0' || name == NULL)
        return;
    p = link_swap_ext(name, "");
    if (strlen(p) < sizeof(link_prog))
        strcpy(link_prog, p);
    free(p);
}

static char    *
link_env(name, def)
    char           *name;
    char           *def;
{
#if defined(AC_HOST_POSIX)
    char           *v;

    v = getenv(name);
    if (v != NULL && v[0] != '\0')
        return v;
#endif
    return def;
}

static int
link_exists(path)
    char           *path;
{
    FILE           *fp;

    fp = fopen(path, "r");
    if (fp == NULL)
        return 0;
    fclose(fp);
    return 1;
}

static int
link_cat(s)
    char           *s;
{
    if (strlen(link_cmd) + strlen(s) + 1 >= sizeof(link_cmd)) {
        fprintf(AC_DIAG_STREAM, "%s: link command too long\n", progname);
        return 0;
    }
    strcat(link_cmd, s);
    return 1;
}

/* Append a quoted file name (paths may hold spaces) */
static int
link_cat_file(dir, name)
    char           *dir;
    char           *name;
{
    return link_cat(" \"") && (dir == NULL || link_cat(dir))
        && link_cat(name) && link_cat("\"");
}

static int
link_system(cmd)
    char           *cmd;
{
#if defined(AC_HOST_POSIX)
    return system(cmd) == 0 ? 0 : LINK_FAIL;
#else
    struct TagItem  tags[1];
    LONG            rc;

    tags[0].ti_Tag = TAG_DONE;
    tags[0].ti_Data = 0;
    rc = SystemTagList((UBYTE *) cmd, tags);
    return rc == 0 ? 0 : LINK_FAIL;
#endif
}

static void
link_remove(name)
    char           *name;
{
#if defined(AC_HOST_POSIX)
    remove(name);
#else
    DeleteFile((UBYTE *) name);
#endif
}

/* Library directory with a trailing '/' or ':' */
static char    *
link_libdir(void)
{
    char           *dir = ls->libdir;
    char           *d;
    size_t          n;

    d = link_env("AC_LIBDIR", AC_DEF_LIBDIR);
    n = strlen(d);
    if (n + 2 >= AC_PATHMAX)
        return AC_DEF_LIBDIR;
    strcpy(dir, d);
    if (n > 0 && dir[n - 1] != '/' && dir[n - 1] != ':')
        strcat(dir, "/");
    return dir;
}

/*
 * Assemble and link.  quiet: no command echo.  Returns 0 or LINK_FAIL.
 */
int
link_run(quiet)
    int             quiet;
{
    char           *a68k;
    char           *alink;
    char           *libdir;
    char            path[AC_PATHMAX * 2];
    int             i;
    int             rc;
    link_init();

    a68k = link_env("AC_A68K", AC_DEF_A68K);
    alink = link_env("AC_ALINK", AC_DEF_ALINK);
    libdir = link_libdir();

    rc = 0;
    for (i = 0; i < link_nasm && rc == 0; i++) {
        link_cmd[0] = '\0';
        if (!link_cat("\"") || !link_cat(a68k) || !link_cat("\" -q \"-o")
            || !link_cat(link_swap_ext(link_asm[i], ".o"))
            || !link_cat("\"") || !link_cat_file(NULL, link_asm[i]))
            return LINK_FAIL;
        if (!quiet) {
            fprintf(stdout, "%s\n", link_cmd);
            fflush(stdout);
        }
        rc = link_system(link_cmd);
        if (rc != 0)
            fprintf(AC_DIAG_STREAM, "%s: assembler failed: %s\n",
                    progname, link_asm[i]);
        else if (link_asm_temp[i])
            link_remove(link_asm[i]);
    }
    if (rc != 0)
        return rc;
    if (link_nobj == 0) {
        fprintf(AC_DIAG_STREAM, "%s: nothing to link\n", progname);
        return LINK_FAIL;
    }
    if (link_prog[0] == '\0')
        strcpy(link_prog, "a.out");

    link_cmd[0] = '\0';
    if (!link_cat("\"") || !link_cat(alink) || !link_cat("\" FROM")
        || !link_cat_file(libdir, link_cclib ? "cc.o" : "c.o"))
        return LINK_FAIL;
    for (i = 0; i < link_nobj; i++)
        if (!link_cat_file(NULL, link_obj[i]))
            return LINK_FAIL;
    if (!link_cat(" TO") || !link_cat_file(NULL, link_prog)
        || !link_cat(" LIB"))
        return LINK_FAIL;
    for (i = 0; i < link_nlib; i++) {
        if (link_lib[i][0] == '\001') {
            if (!link_cat_file(libdir, link_lib[i] + 1))
                return LINK_FAIL;
        } else if (!link_cat_file(NULL, link_lib[i]))
            return LINK_FAIL;
    }
    strcpy(path, libdir);
    strcat(path, "ma.lib");
    if (link_exists(path) && !link_cat_file(NULL, path))
        return LINK_FAIL;
    if (!link_cat_file(libdir, link_cclib ? "cclib.lib" : "ac.lib"))
        return LINK_FAIL;
    strcpy(path, libdir);
    strcat(path, "amiga.lib");
    if (link_exists(path) && !link_cat_file(NULL, path))
        return LINK_FAIL;
    if (!link_cat(" QUIET"))
        return LINK_FAIL;
    if (!quiet) {
        fprintf(stdout, "%s\n", link_cmd);
        fflush(stdout);
    }
    rc = link_system(link_cmd);
    if (rc != 0)
        fprintf(AC_DIAG_STREAM, "%s: link failed: %s\n", progname, link_prog);
    return rc;
}
