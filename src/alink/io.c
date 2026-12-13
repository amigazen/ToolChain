/*
 * Big-endian read/write for Amiga hunk format.
 * C89, standard library only.
 */
#include <stdarg.h>
#include <string.h>
#include "alink.h"

unsigned long read_be32(const unsigned char *p)
{
    return ((unsigned long)(unsigned char)p[0] << 24) |
           ((unsigned long)(unsigned char)p[1] << 16) |
           ((unsigned long)(unsigned char)p[2] << 8) |
           (unsigned long)(unsigned char)p[3];
}

void write_be32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

unsigned long read_be32_at(const unsigned char *base, unsigned long off)
{
    return read_be32(base + off);
}

int write_be32_file(FILE *f, unsigned long v)
{
    unsigned char buf[4];
    write_be32(buf, v);
    return fwrite(buf, 1, 4, f) == 4;
}

/*
 * Diagnostics.  Every message goes to stderr and, when VER <file> was
 * given, to that file as well (Blink keeps the console informed too).
 * Format: "alink: error: <where>: <text>" -- <where> is optional.
 * C89 has no va_copy, so the argument list is started once per stream.
 */
static void diag_put(FILE *f, const char *kind, const char *where,
    const char *fmt, va_list ap)
{
    fputs("alink: ", f);
    if (kind)
        fprintf(f, "%s: ", kind);
    if (where && *where)
        fprintf(f, "%s: ", where);
    vfprintf(f, fmt, ap);
    fputc('\n', f);
    fflush(f);
}

void alink_error_at(struct LinkerContext *ctx, const char *where, const char *fmt, ...)
{
    va_list ap;

    if (ctx)
        ctx->link_errors++;
    va_start(ap, fmt);
    diag_put(stderr, "error", where, fmt, ap);
    va_end(ap);
    if (ctx && ctx->msg_file) {
        va_start(ap, fmt);
        diag_put(ctx->msg_file, "error", where, fmt, ap);
        va_end(ap);
    }
}

void alink_error(struct LinkerContext *ctx, const char *fmt, ...)
{
    va_list ap;

    if (ctx)
        ctx->link_errors++;
    va_start(ap, fmt);
    diag_put(stderr, "error", (const char *)0, fmt, ap);
    va_end(ap);
    if (ctx && ctx->msg_file) {
        va_start(ap, fmt);
        diag_put(ctx->msg_file, "error", (const char *)0, fmt, ap);
        va_end(ap);
    }
}

void alink_warning(struct LinkerContext *ctx, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    diag_put(stderr, "warning", (const char *)0, fmt, ap);
    va_end(ap);
    if (ctx && ctx->msg_file) {
        va_start(ap, fmt);
        diag_put(ctx->msg_file, "warning", (const char *)0, fmt, ap);
        va_end(ap);
    }
}

/* Informational line (VERBOSE file list, summaries). */
void alink_note(struct LinkerContext *ctx, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    diag_put(stderr, (const char *)0, (const char *)0, fmt, ap);
    va_end(ap);
    if (ctx && ctx->msg_file) {
        va_start(ap, fmt);
        diag_put(ctx->msg_file, (const char *)0, (const char *)0, fmt, ap);
        va_end(ap);
    }
}

/*
 * Printable copy of a hunk-format name: p points at the length longword
 * (type byte ignored), the name is padded with NULs.  Four rotating
 * buffers so one message can show several names.
 */
const char *alink_symname(const unsigned char *p)
{
    static char bufs[4][128];
    static int which;
    char *b;
    unsigned long len;
    unsigned long i;
    unsigned char c;

    b = bufs[which];
    which = (which + 1) & 3;
    len = (read_be32(p) & 0x00FFFFFFUL) * 4;
    for (i = 0; i < len && i < sizeof(bufs[0]) - 4; i++) {
        c = p[4 + i];
        if (c == 0)
            break;
        b[i] = (c < 32 || c > 126) ? '?' : (char)c;
    }
    if (i < len && p[4 + i] != 0) {
        b[i++] = '.';
        b[i++] = '.';
        b[i++] = '.';
    }
    b[i] = '\0';
    return b;
}

/* Name of a hunk/block type for messages: "HUNK_CODE" or "$000003F9". */
const char *alink_hunk_type_name(unsigned long type)
{
    static const char *names[] = {
        "HUNK_UNIT", "HUNK_NAME", "HUNK_CODE", "HUNK_DATA", "HUNK_BSS",
        "HUNK_RELOC32", "HUNK_RELOC16", "HUNK_RELOC8", "HUNK_EXT",
        "HUNK_SYMBOL", "HUNK_DEBUG", "HUNK_END", "HUNK_HEADER", "$000003F4",
        "HUNK_OVERLAY", "HUNK_BREAK", "HUNK_DREL32", "HUNK_DREL16",
        "HUNK_DREL8", "HUNK_LIB", "HUNK_INDEX", "HUNK_RELOC32SHORT",
        "HUNK_RELRELOC32", "HUNK_ABSRELOC16"
    };
    static char buf[16];
    unsigned long t;

    t = type & 0x3FFFFFFFUL;  /* drop CHIP/FAST memory flags */
    if (t >= 0x3E7UL && t <= 0x3FEUL)
        return names[t - 0x3E7UL];
    sprintf(buf, "$%08lX", type);
    return buf;
}

/* Static text naming a hunk for messages: "file.o (unit 'x'), hunk 2". */
const char *alink_hunk_where(struct Hunk *h, unsigned long off, int with_off)
{
    static char buf[2][320];
    static int which;
    char *b;
    struct Unit *u;
    int i;
    int idx;

    b = buf[which];
    which ^= 1;
    if (!h || !h->unit_struct) {
        strcpy(b, "?");
        return b;
    }
    u = h->unit_struct;
    idx = -1;
    for (i = 0; i < u->num_hunks; i++)
        if (u->hunk_ptr && u->hunk_ptr[i] == h)
            idx = i;
    if (u->name && u->name[0] && u->obj_name && strstr(u->obj_name, ".lib"))
        sprintf(b, "%.200s(%.60s)", u->obj_name ? u->obj_name : "?", u->name);
    else
        sprintf(b, "%.200s", u->obj_name ? u->obj_name : "?");
    if (idx >= 0)
        sprintf(b + strlen(b), ", hunk %d", idx);
    if (with_off)
        sprintf(b + strlen(b), " +$%lX", off);
    return b;
}
