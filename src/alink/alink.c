/*
 * alink - Amiga DOS object linker.
 * C89, standard library only.
 * Options follow slink (SAS/C) style; see ALINK_VS_SLINK.md.
 *
 * Usage: alink to <output> [options] from <objects...> library <libs...>
 *    or: alink -o <output> [options] <object files|libs|@file...>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "alink.h"

/* WITH/@ file lines: longer lines are an error, never silently split. */
#define ALINK_LINE 1024

static char* verstag = "$VER: alink 1.1 (20/2/2026)";
static char* stack_cookie = "8192";

/* A token that is only '+' or ',' joins names ("a.o + b.o"): drop it
 * when tokenizing so no later parser can take it for a file name. */
static int is_join_token(const char *s)
{
    if (!s || !*s)
        return 0;
    while (*s == '+' || *s == ',')
        s++;
    return *s == '\0';
}

/* fgets() filled the buffer without reaching end of line. */
static int line_too_long(struct LinkerContext *ctx, const char *line, FILE *f, const char *name)
{
    size_t n;

    n = strlen(line);
    if (n == 0 || line[n - 1] == '\n' || feof(f))
        return 0;
    alink_error(ctx, "%s: line longer than %d characters", name, ALINK_LINE - 2);
    return 1;
}

/* Case-insensitive equality for Amiga-style FROM/TO keywords. */
static int ci_eq(const char *a, const char *b)
{
    unsigned char ca;
    unsigned char cb;

    if (!a || !b)
        return 0;
    while (*a && *b) {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z')
            ca = (unsigned char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z')
            cb = (unsigned char)(cb + 32);
        if (ca != cb)
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

/* Remember a LIBRARY argument: slink links its units only when referenced,
 * even when the file is a plain .o. */
static void note_lib_path(struct LinkerContext *ctx, char *p)
{
    char **np;
    int ncap;

    if (ctx->n_lib_paths >= ctx->lib_paths_cap) {
        ncap = ctx->lib_paths_cap ? ctx->lib_paths_cap * 2 : 16;
        np = (char **)realloc(ctx->lib_paths, (size_t)ncap * sizeof(char *));
        if (!np)
            return;  /* out of memory: the file links whole, as before */
        ctx->lib_paths = np;
        ctx->lib_paths_cap = ncap;
    }
    ctx->lib_paths[ctx->n_lib_paths++] = p;
}

static int is_slink_keyword(const char *s)
{
    if (!s || !*s)
        return 0;
    if (ci_eq(s, "to") || ci_eq(s, "from") || ci_eq(s, "root"))
        return 1;
    if (ci_eq(s, "library") || ci_eq(s, "lib") || ci_eq(s, "with"))
        return 1;
    if (ci_eq(s, "ver") || ci_eq(s, "ovlymgr") || ci_eq(s, "xref"))
        return 1;
    if (ci_eq(s, "bufsize") || ci_eq(s, "maxhunk"))
        return 1;
    if (ci_eq(s, "smallcode") || ci_eq(s, "sc"))
        return 1;
    if (ci_eq(s, "smalldata") || ci_eq(s, "sd"))
        return 1;
    if (ci_eq(s, "onedata") || ci_eq(s, "od"))
        return 1;
    if (ci_eq(s, "chip") || ci_eq(s, "fast") || ci_eq(s, "faster"))
        return 1;
    if (ci_eq(s, "stripdebug") || ci_eq(s, "nodebug") || ci_eq(s, "nd"))
        return 1;
    if (ci_eq(s, "noicons") || ci_eq(s, "quiet") || ci_eq(s, "verbose"))
        return 1;
    if (ci_eq(s, "libfd") || ci_eq(s, "libprefix") || ci_eq(s, "libid"))
        return 1;
    if (ci_eq(s, "prelink") || ci_eq(s, "addsym") || ci_eq(s, "noalvs"))
        return 1;
    if (ci_eq(s, "define") || ci_eq(s, "batch") || ci_eq(s, "map"))
        return 1;
    if (ci_eq(s, "plain") || ci_eq(s, "fancy"))
        return 1;
    if (ci_eq(s, "hwidth") || ci_eq(s, "height") || ci_eq(s, "width"))
        return 1;
    if (ci_eq(s, "fwidth") || ci_eq(s, "pwidth") || ci_eq(s, "swidth"))
        return 1;
    if (ci_eq(s, "fndatam") || ci_eq(s, "newocv"))
        return 1;
    if (ci_eq(s, "librevision") || ci_eq(s, "libversion"))
        return 1;
    if (ci_eq(s, "overlay") || strcmp(s, "#") == 0)
        return 1;
    return 0;
}

/* Make room in the list of argument strings for all the words of a line. */
static int room_for_line(struct LinkerContext *ctx, char ***list, int *cap, int used)
{
    char **p;

    if (*cap - used >= ALINK_LINE / 2)
        return 1;
    p = (char **)realloc(*list, (size_t)(*cap * 2 + ALINK_LINE) * sizeof(char *));
    if (!p) {
        alink_error(ctx, "out of memory");
        return 0;
    }
    *list = p;
    *cap = *cap * 2 + ALINK_LINE;
    return 1;
}

static void usage(void)
{
    fprintf(stderr, "usage: alink [from|root] <files...> [to <file>] [with <file>] [ver <file>]\n");
    fprintf(stderr, "            [library|lib <files...>] [xref <file>] [bufsize n] [maxhunk n]\n");
    fprintf(stderr, "            [nodebug|nd] [noicons] [smallcode|sc] [smalldata|sd] [onedata|od]\n");
    fprintf(stderr, "            [fast] [chip] [libfd <file>] [libprefix <prefix>] [libid <id>]\n");
    fprintf(stderr, "            [quiet] [prelink] [addsym] [noalvs] [define sym=val] [verbose]\n");
    fprintf(stderr, "            [faster] [batch] [map <file> [H,X,S,F,L,O]] [plain] [fancy]\n");
    fprintf(stderr, "            [hwidth n] [height n] [width n] [fwidth n] [pwidth n] [swidth n]\n");
    fprintf(stderr, "            [fndatam] [newocv] [ovlymgr <file>] [librevision n] [libversion n]\n");
    fprintf(stderr, "  -o <file>   same as to <file>\n");
    fprintf(stderr, "  -e   preserve empty sections   -r   resident   -f   fragmentation\n");
}

int add_linker_xdefs(struct LinkerContext *ctx)
{
    struct LinkerDefine *d;
    char def_buf[256];
    unsigned int name_len_lw;
    size_t len;
    size_t pad;

    add_linker_xdef(ctx, "__DATA_BAS_\0\0", 3, EXT_DEF, 0);
    add_linker_xdef(ctx, "__DATA_LEN_\0\0", 3, EXT_ABS, 0);
    add_linker_xdef(ctx, "__BSS_LEN_\0\0\0", 3, EXT_ABS, 0);
    add_linker_xdef(ctx, "__RESIDENT\0\0\0", 3, EXT_ABS, 0);
    /* SAS/C small data: base register value, BSS part to clear */
    add_linker_xdef(ctx, "_LinkerDB\0\0\0", 3, EXT_DEF, 0);
    add_linker_xdef(ctx, "__BSSBAS", 2, EXT_DEF, 0);
    add_linker_xdef(ctx, "__BSSLEN", 2, EXT_ABS, 0);

    d = ctx->define_list;
    while (d && d->name) {
        len = strlen(d->name);
        if (len < sizeof(def_buf)) {
            memcpy(def_buf, d->name, len + 1);
            name_len_lw = (unsigned int)((len + 4) / 4);
            pad = (size_t)name_len_lw * 4;
            if (pad > len) {
                memset(def_buf + len, 0, pad - len);
            }
            add_linker_xdef(ctx, def_buf, name_len_lw, EXT_ABS, d->value);
        }
        d = d->next;
    }
    return 0;
}

void alink_init(struct LinkerContext *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->hash_tab_size = ALINK_DEF_HASHTAB;
    ctx->hash_tab_mask = (unsigned short)(ctx->hash_tab_size - 1);
    ctx->hunks_per_unit = ALINK_DEF_HUNKS_PER_UNIT;
    ctx->return_code = 1;
    ctx->rem_empty = 1;
    ctx->xdef_hash_tab = (struct XDEF **)alink_alloc_clear(ctx,
        (unsigned long)ctx->hash_tab_size * sizeof(struct XDEF *));
}

void alink_clear(struct LinkerContext *ctx)
{
    struct LinkerDefine *d;
    struct LinkerDefine *next;

    if (ctx->lib_paths)
        free(ctx->lib_paths);
    ctx->lib_paths = (char **)0;
    ctx->n_lib_paths = 0;
    ctx->lib_paths_cap = 0;
    ctx->units = (struct Unit *)0;
    ctx->code_sections = (struct Section *)0;
    ctx->data_sections = (struct Section *)0;
    ctx->bss_sections = (struct Section *)0;
    ctx->xref_list = (struct XREF *)0;
    ctx->xref_list_tail = (struct XREF *)0;
    ctx->objects = (struct ObjectFile *)0;
    d = ctx->define_list;
    while (d) {
        next = d->next;
        if (d->name)
            free(d->name);
        free(d);
        d = next;
    }
    ctx->define_list = (struct LinkerDefine *)0;
    if (ctx->msg_file && ctx->msg_file != stderr) {
        fclose(ctx->msg_file);
        ctx->msg_file = (FILE *)0;
    }
    if (ctx->arg_strings) {
        int k;

        for (k = 0; k < ctx->n_arg_strings; k++)
            free(ctx->arg_strings[k]);
        free(ctx->arg_strings);
        ctx->arg_strings = (char **)0;
        ctx->n_arg_strings = 0;
    }
    alink_free_all(ctx);
}

int alink_link(struct LinkerContext *ctx, int argc, char **argv)
{
    int i;
    int ninputs;
    int cap;
    char **inputs;
    char **to_free;
    int n_to_free;
    int to_free_cap;
    FILE *atf;
    static char buf[ALINK_LINE];
    char *p;
    char *end;
    char **new_inp;
    char *eq;
    char *endp;
    long lval;
    struct LinkerDefine *def;
    int ret;
    char **expanded_argv;
    int expanded_cap;
    int expanded_argc;
    int ei;
    char *start;
    char save;
    char **av;
    int ac;
    char *q;
    char *seg;
    int *overlay_spec_levels;
    char **overlay_spec_paths;
    int overlay_spec_cap;
    int overlay_spec_n;
    int k;
    int lev;
    int par;
    int last_at_level[32];
    int ord_count[32];
    char **ordered_paths;
    int *ordered_nodes;
    int n_ordered;
    int oi;
    int ni;

    overlay_spec_levels = (int *)0;
    overlay_spec_paths = (char **)0;
    overlay_spec_cap = 0;
    overlay_spec_n = 0;

    if (argc < 2) {
        usage();
        return 1;
    }
    /* Expand WITH and @file: tokenize each line by spaces so "FROM lib:c.o" -> two args */
    expanded_cap = 256;
    expanded_argv = (char **)malloc((size_t)expanded_cap * sizeof(char *));
    if (!expanded_argv) {
        alink_error(ctx, "out of memory");
        return 1;
    }
    to_free = (char **)malloc(512 * sizeof(char *));
    if (!to_free) {
        free(expanded_argv);
        return 1;
    }
    to_free_cap = 512;
    n_to_free = 0;
    expanded_argc = 0;
    i = 1;
    while (i < argc) {
        if (ci_eq(argv[i], "with")) {
            i++;
            if (i >= argc) {
                alink_error(ctx, "with requires an argument");
                for (ei = 0; ei < n_to_free; ei++)
                    free(to_free[ei]);
                free(to_free);
                free(expanded_argv);
                return 1;
            }
            atf = fopen(argv[i], "r");
            if (!atf) {
                alink_error(ctx, "cannot open with-file '%s': %s", argv[i], strerror(errno));
                for (ei = 0; ei < n_to_free; ei++)
                    free(to_free[ei]);
                free(to_free);
                free(expanded_argv);
                return 1;
            }
            if (atf) {
                static char line2[ALINK_LINE];
                char *q;
                char *end2;
                while (fgets(buf, (int)sizeof(buf), atf) && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                    if (line_too_long(ctx, buf, atf, argv[i])) {
                        fclose(atf);
                        for (ei = 0; ei < n_to_free; ei++)
                            free(to_free[ei]);
                        free(to_free);
                        free(expanded_argv);
                        return 1;
                    }
                    p = buf;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    end = p + strlen(p);
                    while (end > p && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
                        end--;
                    *end = '\0';
                    /* Line continuation: * at end of line appends next line */
                    while (end > p && end[-1] == '*') {
                        end--;
                        *end = '\0';
                        if (fgets(line2, (int)sizeof(line2), atf)) {
                            q = line2;
                            while (*q == ' ' || *q == '\t')
                                q++;
                            end2 = q + strlen(q);
                            while (end2 > q && (end2[-1] == '\n' || end2[-1] == '\r'))
                                end2--;
                            *end2 = '\0';
                            if ((size_t)(end - buf + 1 + strlen(q) + 1) <= sizeof(buf)) {
                                *end = ' ';
                                strcpy(end + 1, q);
                                end = buf + strlen(buf);
                            } else {
                                break;
                            }
                        } else {
                            break;
                        }
                    }
                    p = buf;
                    while (*p) {
                        while (*p == ' ' || *p == '\t')
                            p++;
                        if (!*p)
                            break;
                        start = p;
                        while (*p && *p != ' ' && *p != '\t')
                            p++;
                        if (p > start) {
                            save = *p;
                            *p = '\0';
                            if (is_join_token(start)) {
                                *p = save;
                                continue;
                            }
                            if (expanded_argc >= expanded_cap) {
                                expanded_cap *= 2;
                                new_inp = (char **)realloc(expanded_argv, (size_t)expanded_cap * sizeof(char *));
                                if (!new_inp) {
                                    for (ei = 0; ei < n_to_free; ei++)
                                        free(to_free[ei]);
                                    free(to_free);
                                    free(expanded_argv);
                                    return 1;
                                }
                                expanded_argv = new_inp;
                            }
                            to_free[n_to_free] = strdup(start);
                            if (to_free[n_to_free]) {
                                expanded_argv[expanded_argc++] = to_free[n_to_free];
                                n_to_free++;
                            }
                            *p = save;
                        }
                    }
                }
                fclose(atf);
            }
            i++;
            continue;
        }
        if (argv[i][0] == '@') {
            atf = fopen(argv[i] + 1, "r");
            if (!atf) {
                alink_error(ctx, "cannot open response file '%s': %s", argv[i] + 1, strerror(errno));
                for (ei = 0; ei < n_to_free; ei++)
                    free(to_free[ei]);
                free(to_free);
                free(expanded_argv);
                return 1;
            }
            if (atf) {
                while (fgets(buf, (int)sizeof(buf), atf) && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                    p = buf;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    end = p + strlen(p);
                    while (end > p && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
                        end--;
                    *end = '\0';
                    while (*p) {
                        while (*p == ' ' || *p == '\t')
                            p++;
                        if (!*p)
                            break;
                        start = p;
                        while (*p && *p != ' ' && *p != '\t')
                            p++;
                        if (p > start) {
                            save = *p;
                            *p = '\0';
                            if (is_join_token(start)) {
                                *p = save;
                                continue;
                            }
                            if (expanded_argc >= expanded_cap) {
                                expanded_cap *= 2;
                                new_inp = (char **)realloc(expanded_argv, (size_t)expanded_cap * sizeof(char *));
                                if (!new_inp) {
                                    for (ei = 0; ei < n_to_free; ei++)
                                        free(to_free[ei]);
                                    free(to_free);
                                    free(expanded_argv);
                                    return 1;
                                }
                                expanded_argv = new_inp;
                            }
                            to_free[n_to_free] = strdup(start);
                            if (to_free[n_to_free]) {
                                expanded_argv[expanded_argc++] = to_free[n_to_free];
                                n_to_free++;
                            }
                            *p = save;
                        }
                    }
                }
                fclose(atf);
            }
            i++;
            continue;
        }
        if (expanded_argc >= expanded_cap) {
            expanded_cap *= 2;
            new_inp = (char **)realloc(expanded_argv, (size_t)expanded_cap * sizeof(char *));
            if (!new_inp) {
                for (ei = 0; ei < n_to_free; ei++)
                    free(to_free[ei]);
                free(to_free);
                free(expanded_argv);
                return 1;
            }
            expanded_argv = new_inp;
        }
        expanded_argv[expanded_argc++] = argv[i++];
    }
    av = expanded_argv;
    ac = expanded_argc;

    ctx->out_name[0] = '\0';
    ninputs = 0;
    cap = 64;
    inputs = (char **)malloc((size_t)(cap + 1) * sizeof(char *));
    if (!inputs) {
        for (ei = 0; ei < n_to_free; ei++)
            free(to_free[ei]);
        free(to_free);
        free(expanded_argv);
        return 1;
    }

    i = 0;
    while (i < ac) {
        if (ci_eq(av[i], "to")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "to requires an argument");
                free(to_free);
                free(inputs);
                free(expanded_argv);
                return 1;
            }
            strncpy(ctx->out_name, av[i], 255);
            ctx->out_name[255] = '\0';
            i++;
            continue;
        }
        if (ci_eq(av[i], "from") || ci_eq(av[i], "root")) {
            i++;
            while (i < ac && !is_slink_keyword(av[i]) && av[i][0] != '-') {
                p = av[i];
                if (strchr(p, ',') || strchr(p, '+')) {
                    start = p;
                    while (*start && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                        q = start;
                        while (*q && *q != ',' && *q != '+')
                            q++;
                        if (q > start) {
                            seg = (char *)malloc((size_t)(q - start + 1));
                            if (seg) {
                                memcpy(seg, start, (size_t)(q - start));
                                seg[q - start] = '\0';
                                to_free[n_to_free++] = seg;
                                if (ninputs >= cap) {
                                    cap *= 2;
                                    new_inp = (char **)realloc(inputs, (size_t)(cap + 1) * sizeof(char *));
                                    if (!new_inp) {
                                        for (ei = 0; ei < n_to_free; ei++)
                                            free(to_free[ei]);
                                        free(to_free);
                                        free(expanded_argv);
                                        free(inputs);
                                        return 1;
                                    }
                                    inputs = new_inp;
                                }
                                inputs[ninputs++] = seg;
                            }
                        }
                        if (*q)
                            q++;
                        start = q;
                    }
                    i++;
                } else {
                    if (ninputs >= cap) {
                        cap *= 2;
                        new_inp = (char **)realloc(inputs, (size_t)(cap + 1) * sizeof(char *));
                        if (!new_inp) {
                            alink_error(ctx, "out of memory");
                            for (ei = 0; ei < n_to_free; ei++)
                                free(to_free[ei]);
                            free(to_free);
                            free(expanded_argv);
                            free(inputs);
                            return 1;
                        }
                        inputs = new_inp;
                    }
                    inputs[ninputs++] = av[i++];
                }
            }
            continue;
        }
        if (ci_eq(av[i], "library") || ci_eq(av[i], "lib")) {
            i++;
            while (i < ac && !is_slink_keyword(av[i]) && av[i][0] != '-') {
                p = av[i];
                if (strchr(p, ',') || strchr(p, '+')) {
                    start = p;
                    while (*start && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                        q = start;
                        while (*q && *q != ',' && *q != '+')
                            q++;
                        if (q > start) {
                            seg = (char *)malloc((size_t)(q - start + 1));
                            if (seg) {
                                memcpy(seg, start, (size_t)(q - start));
                                seg[q - start] = '\0';
                                to_free[n_to_free++] = seg;
                                if (ninputs >= cap) {
                                    cap *= 2;
                                    new_inp = (char **)realloc(inputs, (size_t)(cap + 1) * sizeof(char *));
                                    if (!new_inp) {
                                        for (ei = 0; ei < n_to_free; ei++)
                                            free(to_free[ei]);
                                        free(to_free);
                                        free(expanded_argv);
                                        free(inputs);
                                        return 1;
                                    }
                                    inputs = new_inp;
                                }
                                inputs[ninputs++] = seg;
                                note_lib_path(ctx, seg);
                            }
                        }
                        if (*q)
                            q++;
                        start = q;
                    }
                    i++;
                } else {
                    if (ninputs >= cap) {
                        cap *= 2;
                        new_inp = (char **)realloc(inputs, (size_t)(cap + 1) * sizeof(char *));
                        if (!new_inp) {
                            for (ei = 0; ei < n_to_free; ei++)
                                free(to_free[ei]);
                            free(to_free);
                            free(expanded_argv);
                            free(inputs);
                            return 1;
                        }
                        inputs = new_inp;
                    }
                    note_lib_path(ctx, av[i]);
                    inputs[ninputs++] = av[i++];
                }
            }
            continue;
        }
        if (ci_eq(av[i], "overlay")) {
            ctx->overlay_mode = 1;
            i++;
            overlay_spec_cap = 256;
            overlay_spec_levels = (int *)malloc((size_t)overlay_spec_cap * sizeof(int));
            overlay_spec_paths = (char **)malloc((size_t)overlay_spec_cap * sizeof(char *));
            if (overlay_spec_levels && overlay_spec_paths) {
                overlay_spec_n = 0;
                while (i < ac && strcmp(av[i], "#") != 0 && !is_slink_keyword(av[i])) {
                    p = av[i];
                    lev = 0;
                    while (*p == '*') {
                        lev++;
                        p++;
                    }
                    if (*p && overlay_spec_n < overlay_spec_cap && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                        to_free[n_to_free] = strdup(p);
                        if (to_free[n_to_free]) {
                            overlay_spec_paths[overlay_spec_n] = to_free[n_to_free];
                            overlay_spec_levels[overlay_spec_n] = lev;
                            overlay_spec_n++;
                            n_to_free++;
                        }
                    }
                    i++;
                }
                if (i < ac && ci_eq(av[i], "#"))
                    i++;
            }
            continue;
        }
        if (ci_eq(av[i], "smallcode") || ci_eq(av[i], "sc")) {
            ctx->small_code = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "smalldata") || ci_eq(av[i], "sd")) {
            ctx->small_data = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "chip")) {
            ctx->chip_opt = 1;
            ctx->fast_opt = 0;
            i++;
            continue;
        }
        if (ci_eq(av[i], "fast")) {
            ctx->fast_opt = 1;
            ctx->chip_opt = 0;
            i++;
            continue;
        }
        if (ci_eq(av[i], "faster")) {
            i++;
            continue;
        }
        if (ci_eq(av[i], "stripdebug") || ci_eq(av[i], "nodebug") || ci_eq(av[i], "nd")) {
            ctx->no_debug = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "verbose")) {
            ctx->verbose = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "quiet")) {
            ctx->quiet = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "onedata") || ci_eq(av[i], "od")) {
            ctx->small_data = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "ver")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "ver requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            ctx->verify_file = av[i];
            i++;
            continue;
        }
        if (ci_eq(av[i], "ovlymgr")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "ovlymgr requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            ctx->ovlymgr_file = av[i];
            i++;
            continue;
        }
        if (ci_eq(av[i], "xref")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "xref requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            ctx->xref_file = av[i];
            i++;
            continue;
        }
        if (ci_eq(av[i], "bufsize")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "bufsize requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            lval = strtol(av[i], &endp, 0);
            if (endp != av[i] && *endp == '\0' && lval >= 0)
                ctx->bufsize_val = (unsigned long)lval;
            else
                alink_warning(ctx, "ignoring bad BUFSIZE value '%s'", av[i]);
            i++;
            continue;
        }
        if (ci_eq(av[i], "maxhunk")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "maxhunk requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            lval = strtol(av[i], &endp, 0);
            if (endp != av[i] && *endp == '\0' && lval > 0)
                ctx->maxhunk_val = (unsigned long)lval;
            else
                alink_warning(ctx, "ignoring bad MAXHUNK value '%s'", av[i]);
            i++;
            continue;
        }
        if (ci_eq(av[i], "noicons")) {
            ctx->noicons = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "prelink")) {
            ctx->prelink = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "addsym")) {
            ctx->addsym = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "noalvs")) {
            ctx->noalvs = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "batch")) {
            ctx->batch = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "define")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "define requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(inputs);
                return 1;
            }
            eq = strchr(av[i], '=');
            if (eq && eq != av[i]) {
                def = (struct LinkerDefine *)malloc(sizeof(struct LinkerDefine));
                if (def) {
                    *eq = '\0';
                    def->name = strdup(av[i]);
                    def->value = (unsigned long)strtoul(eq + 1, &endp, 0);
                    *eq = '=';
                    def->next = ctx->define_list;
                    ctx->define_list = def;
                }
            }
            i++;
            continue;
        }
        if (ci_eq(av[i], "map")) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "map requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            ctx->map_file = av[i];
            ctx->map_opts[0] = '\0';
            i++;
            if (i < ac && av[i][0] && av[i][0] != '-' && !is_slink_keyword(av[i])) {
                if (strlen(av[i]) < sizeof(ctx->map_opts))
                    strcpy(ctx->map_opts, av[i]);
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "plain")) {
            ctx->map_plain = 1;
            ctx->map_fancy = 0;
            i++;
            continue;
        }
        if (ci_eq(av[i], "fancy")) {
            ctx->map_fancy = 1;
            ctx->map_plain = 0;
            i++;
            continue;
        }
        if (ci_eq(av[i], "hwidth")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_hwidth = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "height")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_height = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "width")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_width = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "fwidth")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_fwidth = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "pwidth")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_pwidth = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "swidth")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->map_swidth = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "fndatam")) {
            ctx->fndatam = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "newocv")) {
            ctx->newocv = 1;
            i++;
            continue;
        }
        if (ci_eq(av[i], "libfd")) {
            i++;
            if (i < ac) {
                ctx->libfd_file = av[i];
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "libprefix")) {
            i++;
            if (i < ac) {
                ctx->libprefix_str = av[i];
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "libid")) {
            i++;
            if (i < ac) {
                ctx->libid_str = av[i];
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "librevision")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->librevision = (int)lval;
                i++;
            }
            continue;
        }
        if (ci_eq(av[i], "libversion")) {
            i++;
            if (i < ac) {
                lval = strtol(av[i], &endp, 0);
                if (endp != av[i])
                    ctx->libversion = (int)lval;
                i++;
            }
            continue;
        }
        if (strcmp(av[i], "-o") == 0) {
            i++;
            if (i >= ac) {
                alink_error(ctx, "-o requires an argument");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(inputs);
                return 1;
            }
            strncpy(ctx->out_name, av[i], 255);
            ctx->out_name[255] = '\0';
            i++;
            continue;
        }
        if (strcmp(av[i], "-s") == 0) {
            ctx->small_code = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-d") == 0) {
            ctx->small_data = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-e") == 0) {
            ctx->rem_empty = 0;
            i++;
            continue;
        }
        if (strcmp(av[i], "-c") == 0) {
            ctx->chip_opt = 1;
            ctx->fast_opt = 0;
            i++;
            continue;
        }
        if (strcmp(av[i], "-r") == 0) {
            ctx->res_opt = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-f") == 0) {
            ctx->frag_opt = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-n") == 0) {
            ctx->no_debug = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-v") == 0) {
            ctx->verbose = 1;
            i++;
            continue;
        }
        if (strcmp(av[i], "-q") == 0) {
            ctx->quiet = 1;
            i++;
            continue;
        }
        if (av[i][0] == '@') {
            atf = fopen(av[i] + 1, "r");
            if (!atf) {
                alink_error(ctx, "cannot open response file '%s': %s", av[i] + 1, strerror(errno));
                for (ei = 0; ei < n_to_free; ei++)
                    free(to_free[ei]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            if (atf) {
                while (fgets(buf, (int)sizeof(buf), atf) && room_for_line(ctx, &to_free, &to_free_cap, n_to_free)) {
                    if (ninputs >= cap) {
                        /* inputs[] grows as for a FROM list (was: stop at 64) */
                        new_inp = (char **)realloc(inputs, (size_t)(cap * 2 + 1) * sizeof(char *));
                        if (!new_inp) {
                            alink_error(ctx, "out of memory");
                            break;
                        }
                        inputs = new_inp;
                        cap *= 2;
                    }
                    p = buf;
                    while (*p == ' ' || *p == '\t')
                        p++;
                    end = p + strlen(p);
                    while (end > p && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
                        end--;
                    *end = '\0';
                    if (*p) {
                        to_free[n_to_free] = strdup(p);
                        if (to_free[n_to_free]) {
                            inputs[ninputs++] = to_free[n_to_free];
                            n_to_free++;
                        }
                    }
                }
                fclose(atf);
            }
            i++;
            continue;
        }
        if (is_join_token(av[i])) {
            i++;
            continue;
        }
        if (av[i][0] == '-') {
            alink_error(ctx, "unknown option '%s' (see alink without arguments for usage)", av[i]);
            for (i = 0; i < n_to_free; i++)
                free(to_free[i]);
            free(to_free);
            free(expanded_argv);
            free(inputs);
            return 1;
        }
        if (ninputs >= cap) {
            cap *= 2;
            new_inp = (char **)realloc(inputs, (size_t)(cap + 1) * sizeof(char *));
            if (!new_inp) {
                alink_error(ctx, "out of memory");
                for (i = 0; i < n_to_free; i++)
                    free(to_free[i]);
                free(to_free);
                free(expanded_argv);
                free(inputs);
                return 1;
            }
            inputs = new_inp;
        }
        inputs[ninputs++] = av[i++];
    }

    inputs[ninputs] = (char *)0;

    if (ninputs == 0) {
        alink_error(ctx, "no input files (give FROM <objects> or object names)");
        free(to_free);
        free(expanded_argv);
        free(inputs);
        return 1;
    }

    /* VER file gets a copy of every message; the console keeps them too. */
    if (ctx->verify_file) {
        ctx->msg_file = fopen(ctx->verify_file, "w");
        if (ctx->msg_file == (FILE *)0) {
            alink_error(ctx, "cannot create VER file '%s': %s", ctx->verify_file, strerror(errno));
            free(to_free);
            free(expanded_argv);
            free(inputs);
            return 1;
        }
    }

    ret = add_linker_xdefs(ctx);
    if (ret != 0) {
        for (i = 0; i < n_to_free; i++)
            free(to_free[i]);
        free(to_free);
        free(expanded_argv);
        free(inputs);
        return 1;
    }
    if (ctx->overlay_mode && overlay_spec_n > 0 && overlay_spec_levels && overlay_spec_paths) {
        for (k = 0; k < 32; k++) {
            last_at_level[k] = -1;
            ord_count[k] = 0;
        }
        ctx->n_overlay_nodes = overlay_spec_n;
        ctx->overlay_nodes = (struct OverlayNode *)alink_alloc_clear(ctx, (unsigned long)overlay_spec_n * sizeof(struct OverlayNode));
        for (k = 0; k < overlay_spec_n; k++) {
            lev = overlay_spec_levels[k];
            par = (lev > 0) ? last_at_level[lev - 1] : -1;
            ctx->overlay_nodes[k].level = lev;
            ctx->overlay_nodes[k].ordinate = ++ord_count[lev];
            ctx->overlay_nodes[k].parent_index = par;
            ctx->overlay_nodes[k].nfiles = 1;
            ctx->overlay_nodes[k].files = (char **)alink_alloc(ctx, sizeof(char *));
            ctx->overlay_nodes[k].files[0] = overlay_spec_paths[k];
            last_at_level[lev] = k;
        }
        free(overlay_spec_levels);
        free(overlay_spec_paths);
        overlay_spec_levels = (int *)0;
        overlay_spec_paths = (char **)0;
        n_ordered = (ctx->ovlymgr_file && ctx->ovlymgr_file[0]) ? 1 : 0;
        n_ordered += ninputs;
        for (k = 0; k < ctx->n_overlay_nodes; k++)
            n_ordered += ctx->overlay_nodes[k].nfiles;
        ordered_paths = (char **)malloc((size_t)(n_ordered + 1) * sizeof(char *));
        ordered_nodes = (int *)malloc((size_t)n_ordered * sizeof(int));
        if (ordered_paths && ordered_nodes) {
            oi = 0;
            if (ctx->ovlymgr_file && ctx->ovlymgr_file[0]) {
                ordered_paths[oi] = (char *)ctx->ovlymgr_file;
                ordered_nodes[oi] = -1;
                oi++;
            }
            for (ni = 0; ni < ninputs; ni++) {
                ordered_paths[oi] = inputs[ni];
                ordered_nodes[oi] = -1;
                oi++;
            }
            for (k = 0; k < ctx->n_overlay_nodes; k++) {
                for (par = 0; par < ctx->overlay_nodes[k].nfiles; par++) {
                    ordered_paths[oi] = ctx->overlay_nodes[k].files[par];
                    ordered_nodes[oi] = k;
                    oi++;
                }
            }
            ordered_paths[oi] = (char *)0;
            ret = read_units(ctx, ordered_paths, ordered_nodes, n_ordered);
            free(ordered_paths);
            free(ordered_nodes);
        } else {
            ret = read_units(ctx, inputs, (const int *)0, ninputs);
            if (ordered_paths)
                free(ordered_paths);
            if (ordered_nodes)
                free(ordered_nodes);
        }
    } else {
        if (overlay_spec_levels)
            free(overlay_spec_levels);
        if (overlay_spec_paths)
            free(overlay_spec_paths);
        ret = read_units(ctx, inputs, (const int *)0, ninputs);
    }
    /*
     * Keyword values (MAP, XREF, LIBFD, ...) point into these strings and
     * are used until the end: alink_clear frees them.
     */
    ctx->arg_strings = to_free;
    ctx->n_arg_strings = n_to_free;
    free(expanded_argv);
    free(inputs);
    if (ret != 0)
        return 1;

    select_units(ctx);
    kill_unselected(ctx);
    kill_zero_sections(ctx);
    resolve_common(ctx);
    combine_bss_onto_data(ctx);
    merge_near_data(ctx);
    prepare_overlay_stubs(ctx);
    prepare_jump_stubs(ctx);
    set_section_ids(ctx);
    calc_hunk_offsets(ctx);
    prepare_ref16_stubs(ctx);
    set_lnk_xdef(ctx);
    correction(ctx);

    ret = write_map_file(ctx);
    if (ret != 0)
        return 1;
    ret = write_xref_file(ctx);
    if (ret != 0)
        return 1;
    if (ctx->out_name[0]) {
        ret = write_load_file(ctx);
        if (ret != 0)
            return 1;
    }

    /*
     * A load file with unresolved or bad references must not survive:
     * make would see it as newer than its objects and never relink.
     */
    if (ctx->link_errors) {
        if (ctx->out_name[0])
            remove(ctx->out_name);
        alink_note(ctx, "%d error%s, '%s' not written", ctx->link_errors,
            ctx->link_errors == 1 ? "" : "s",
            ctx->out_name[0] ? ctx->out_name : "(no output)");
        ctx->return_code = 10;
        return 10;
    }
    ctx->return_code = 0;
    return 0;
}

int main(int argc, char **argv)
{
    struct LinkerContext ctx;
    int ret;

    alink_init(&ctx);
    ret = alink_link(&ctx, argc, argv);
    alink_clear(&ctx);
    return ret;
}
