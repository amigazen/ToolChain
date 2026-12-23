/*
 * Read Amiga object files and parse units/hunks.
 * C89, standard library only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "alink.h"

/*
 * Position of the reader, for messages: the file being read, the start of
 * its data and whether a hunk is being parsed (its index is hunk_cnt).
 */
static const unsigned char *obj_base;
static int in_hunk;

static const char *read_where(struct LinkerContext *ctx, const unsigned char *p)
{
    static char buf[360];
    struct Unit *u;

    sprintf(buf, "%.200s", ctx->obj_name ? ctx->obj_name : "?");
    u = ctx->active_unit;
    if (u && u->from_lib && u->name && u->name[0])
        sprintf(buf + strlen(buf), "(%.60s)", u->name);
    if (in_hunk)
        sprintf(buf + strlen(buf), ", hunk %u", (unsigned)ctx->hunk_cnt);
    if (p && obj_base)
        sprintf(buf + strlen(buf), ", offset $%lX", (unsigned long)(p - obj_base));
    return buf;
}

/* Report a malformed block; what is a format with one %s for the type. */
static const unsigned char *bad_block(struct LinkerContext *ctx,
    const unsigned char *p, const char *what, unsigned long type)
{
    alink_error_at(ctx, read_where(ctx, p), what, alink_hunk_type_name(type));
    return (const unsigned char *)0;
}

static unsigned long reloc_width(unsigned long block_type)
{
    if (block_type == HUNK_RELOC16 || block_type == HUNK_DREL16)
        return 2;
    if (block_type == HUNK_RELOC8 || block_type == HUNK_DREL8)
        return 1;
    return 4;
}

static unsigned long ext_width(unsigned char ext_type)
{
    if (ext_type == EXT_REF16 || ext_type == EXT_DEXT16 || ext_type == EXT_ABSREF16)
        return 2;
    if (ext_type == EXT_REF8 || ext_type == EXT_DEXT8 || ext_type == EXT_ABSREF8)
        return 1;
    return 4;
}

/*
 * Every patch offset must lie inside the hunk's data; a bad one would
 * otherwise write past the buffer during relocation.
 */
static int check_offsets(struct LinkerContext *ctx, struct Hunk *hunk,
    const unsigned char *q, unsigned long count, unsigned long width,
    const char *kind)
{
    unsigned long k;
    unsigned long off;

    for (k = 0; k < count; k++) {
        off = read_be32(q + k * 4);
        if (!hunk->hunk_data) {
            alink_error_at(ctx, read_where(ctx, q + k * 4),
                "%s patches a hunk with no data (BSS)", kind);
            return 0;
        }
        if (off + width > hunk->data_size || off + width < off) {
            alink_error_at(ctx, read_where(ctx, q + k * 4),
                "%s offset $%lX is outside the hunk (size $%lX)",
                kind, off, hunk->data_size);
            return 0;
        }
    }
    return 1;
}

static unsigned int symbol_hash(const unsigned char *name_ptr, unsigned int name_len_lw)
{
    unsigned int i;
    unsigned int j;
    unsigned int h = 0;
    unsigned long word;
    for (i = 0; i < name_len_lw; i++) {
        word = read_be32(name_ptr + (unsigned long)i * 4);
        for (j = 0; j < 4; j++)
            h = h * 3 + (unsigned int)((word >> (24 - j * 8)) & 0xFF);
    }
    return h;
}

static struct Section *get_section(struct LinkerContext *ctx, unsigned long type,
    const char *name, unsigned long memflags)
{
    struct Section **head;
    struct Section *sec;
    struct Section *prev;
    const char *n;
    int node;

    node = -1;
    if (ctx->active_unit && ctx->active_unit->overlay_node >= 0 && ctx->overlay_nodes)
        node = ctx->active_unit->overlay_node;
    if (node >= 0) {
        if (type == HUNK_CODE)
            head = &ctx->overlay_nodes[node].code_sections;
        else if (type == HUNK_DATA)
            head = &ctx->overlay_nodes[node].data_sections;
        else
            head = &ctx->overlay_nodes[node].bss_sections;
    } else {
        if (type == HUNK_CODE)
            head = &ctx->code_sections;
        else if (type == HUNK_DATA)
            head = &ctx->data_sections;
        else
            head = &ctx->bss_sections;
    }

    n = (name && name[0]) ? name : "UNNAMED";

    if (ctx->small_code && type == HUNK_CODE && *head && !memflags) {
        prev = (struct Section *)0;
        for (sec = *head; sec; sec = sec->next)
            if (!sec->memflags)
                prev = sec;
        if (prev)
            return prev;
    }
    if (ctx->small_data && (type == HUNK_DATA || type == HUNK_BSS) && *head
        && !memflags) {
        prev = (struct Section *)0;
        for (sec = *head; sec; sec = sec->next)
            if (!sec->memflags)
                prev = sec;
        if (prev)
            return prev;
    }

    if (!ctx->frag_opt) {
        for (sec = *head; sec; sec = sec->next) {
            if (sec->type == type && sec->memflags == memflags
                && strcmp(sec->section_name, n) == 0)
                return sec;
        }
    }

    sec = create_section_overlay(ctx, type, n, node);
    if (!sec)
        return (struct Section *)0;
    sec->memflags = memflags;
    sec->section_id = (unsigned long)ctx->id_cnt++;
    return sec;
}

static void get_name(struct LinkerContext *ctx, unsigned long name_len_lw,
    unsigned char *name_buf, const unsigned char **ptr_inout,
    const unsigned char *end)
{
    unsigned long len_bytes;
    unsigned long to_copy;
    const unsigned char *p;

    p = *ptr_inout;
    len_bytes = name_len_lw * 4;
    if (len_bytes == 0) {
        strcpy((char *)name_buf, "UNNAMED");
        return;
    }
    to_copy = len_bytes;
    if (to_copy > ALINK_SECNAMESZ - 1)
        to_copy = ALINK_SECNAMESZ - 1;
    if (p + to_copy > end)
        to_copy = (unsigned long)(end - p);
    memcpy(name_buf, p, (size_t)to_copy);
    name_buf[to_copy] = '\0';
    *ptr_inout = p + len_bytes;
}

static int add_xdef(struct LinkerContext *ctx, struct Unit *unit,
    struct Section *sec, unsigned char *xdef_ptr);
static int add_xref(struct LinkerContext *ctx, struct Hunk *hunk,
    unsigned char *xref_ptr, unsigned char ref_type);

/*
 * Parse one hunk's trailing blocks (RELOC8/16/32, EXT, SYMBOL, DEBUG, END).
 * Returns pointer after the hunk, or NULL on error.
 */
static const unsigned char *parse_hunk_blocks(struct LinkerContext *ctx,
    struct Hunk *hunk, const unsigned char *p, const unsigned char *end)
{
    unsigned long block_type;
    unsigned long count;
    unsigned long name_len_lw;
    unsigned char ext_type;
    unsigned long val;
    unsigned long num_offsets;
    unsigned long skip;
    char kindbuf[128];

    for (;;) {
        if (p + 4 > end)
            return bad_block(ctx, p, "end of file before %s", HUNK_END);
        block_type = read_be32(p);
        p += 4;

        if (block_type == HUNK_END)
            return p;

        if (block_type == HUNK_RELOC32) {
            if (hunk->hunk_reloc32)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc32 = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }

        if (block_type == HUNK_RELOC16) {
            if (hunk->hunk_reloc16)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc16 = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }

        if (block_type == HUNK_RELOC8) {
            if (hunk->hunk_reloc8)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc8 = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }

        if (block_type == HUNK_DREL32) {
            if (hunk->hunk_reloc32d)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc32d = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }
        if (block_type == HUNK_DREL16) {
            if (hunk->hunk_reloc16d)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc16d = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }
        if (block_type == HUNK_DREL8) {
            if (hunk->hunk_reloc8d)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_reloc8d = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                count = read_be32(p);
                p += 4;
                if (count == 0)
                    break;
                if (p + 4 + (unsigned long)count * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                if (!check_offsets(ctx, hunk, p + 4, count, reloc_width(block_type),
                        alink_hunk_type_name(block_type)))
                    return (const unsigned char *)0;
                p += 4 + count * 4;
            }
            continue;
        }

        if (block_type == HUNK_EXT) {
            if (hunk->hunk_extern)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_extern = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                val = read_be32(p);
                name_len_lw = val & 0x00FFFFFFUL;
                p += 4;
                if (name_len_lw == 0)
                    break;
                if (p + (unsigned long)name_len_lw * 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                /* High bit set = XREF; else XDEF (type in high byte) */
                if (val & 0x80000000UL) {
                    /* Keep the full type byte: EXT_REF32 is 129, not 1. */
                    ext_type = (unsigned char)((val >> 24) & 0xFF);
                    p += name_len_lw * 4;
                    if (p + 4 > end)
                        return bad_block(ctx, p, "truncated %s block", block_type);
                    /* COMMON/RELCOMMON carry a size longword before the count. */
                    if (ext_type == EXT_COMMON || ext_type == EXT_RELCOMMON) {
                        p += 4;
                        if (p + 4 > end)
                            return bad_block(ctx, p, "truncated %s block", block_type);
                    }
                    num_offsets = read_be32(p);
                    p += 4;
                    if (p + (unsigned long)num_offsets * 4 > end)
                        return bad_block(ctx, p, "truncated %s block", block_type);
                    if (ext_type != EXT_COMMON && ext_type != EXT_RELCOMMON) {
                        sprintf(kindbuf, "reference to '%.100s'",
                            alink_symname(p - 4 - 4 - (size_t)(name_len_lw * 4)));
                        if (!check_offsets(ctx, hunk, p, num_offsets, ext_width(ext_type), kindbuf))
                            return (const unsigned char *)0;
                    }
                    if (ext_type == EXT_REF32 || ext_type == EXT_RELREF32)
                        hunk->num_xrefs += (short)(num_offsets & 0xFFFF);
                    if (ext_type == EXT_COMMON || ext_type == EXT_RELCOMMON) {
                        /* Not linked yet: report instead of misreading. */
                        alink_error_at(ctx, read_where(ctx, p),
                            "COMMON symbol '%s' is not supported",
                            alink_symname(p - 4 - 4 - 4 - (size_t)(name_len_lw * 4)));
                    } else if (add_xref(ctx, hunk, (unsigned char *)p - 4 - 4 - (size_t)(name_len_lw * 4), ext_type) != 0)
                        return (const unsigned char *)0;
                    p += num_offsets * 4;
                } else {
                    ext_type = (unsigned char)(val >> 24);
                    p += name_len_lw * 4;
                    if (p + 4 > end)
                        return bad_block(ctx, p, "truncated %s block", block_type);
                    p += 4;
                    if (add_xdef(ctx, ctx->active_unit, hunk->hunk_section, (unsigned char *)p - 4 - 4 - (size_t)(name_len_lw * 4)) != 0)
                        return (const unsigned char *)0;
                }
            }
            continue;
        }

        if (block_type == HUNK_SYMBOL) {
            if (hunk->hunk_symbol)
                return bad_block(ctx, p - 4, "more than one %s block in this hunk", block_type);
            hunk->hunk_symbol = (unsigned char *)p;
            for (;;) {
                if (p + 4 > end)
                    return bad_block(ctx, p, "truncated %s block", block_type);
                name_len_lw = read_be32(p) & 0x00FFFFFFUL;
                p += 4;
                if (name_len_lw == 0)
                    break;
                p += name_len_lw * 4 + 4;
            }
            continue;
        }

        if (block_type == HUNK_DEBUG) {
            if (p + 4 > end)
                return bad_block(ctx, p, "truncated %s block", block_type);
            skip = read_be32(p);
            if (p + 4 + (unsigned long)skip * 4 > end || skip > 0x3FFFFFFFUL)
                return bad_block(ctx, p - 4, "truncated %s block", block_type);
            if (!ctx->no_debug) {
                /* keep them all: one SAS/C LINE block per source file */
                struct DebugBlock *db, **tail;

                db = (struct DebugBlock *)alink_alloc_clear(ctx, sizeof(struct DebugBlock));
                if (!db)
                    return (const unsigned char *)0;
                db->p = (unsigned char *)p;
                for (tail = &hunk->hunk_debug; *tail; tail = &(*tail)->next)
                    ;
                *tail = db;
            }
            p += 4 + (unsigned long)skip * 4;
            continue;
        }

        /*
         * A new hunk or unit without HUNK_END: tolerate it as the end of
         * this hunk.  Anything else is a block alink cannot link.
         */
        if (block_type == HUNK_CODE || block_type == HUNK_DATA || block_type == HUNK_BSS
            || block_type == HUNK_NAME || block_type == HUNK_UNIT)
            return p - 4;
        return bad_block(ctx, p - 4, "unsupported block %s inside a hunk", block_type);
    }
}

/*
 * Add one unit: parse hunks from *offset until the next HUNK_UNIT, PHX!
 * or end of file; advance *offset past what was parsed.
 * Returns 1 if the next block is HUNK_UNIT, 0 at PHX!, end of file or a
 * block that is not a hunk (the caller reports it), -1 after an error.
 */
static int add_unit_inner(struct LinkerContext *ctx, const unsigned char *data,
    unsigned long size, unsigned long *offset)
{
    unsigned long type;
    unsigned long hunk_size_lw;
    unsigned long hunk_size;
    struct Section *sec;
    struct Hunk *hunk;
    const unsigned char *p;
    const unsigned char *end;
    const unsigned char *blk;
    unsigned long name_len_lw;
    int idx;
    struct Unit *unit;

    unit = ctx->active_unit;
    if (!unit)
        return 0;

    end = data + size;
    p = data + *offset;
    ctx->hunk_cnt = 0;
    in_hunk = 0;

    while (p + 4 <= end) {
        blk = p;
        type = read_be32(p);
        p += 4;

        if (type == HUNK_UNIT)
            return 1;
        if (type == ALINK_PHX_MAGIC)
            return 0;

        if (type == HUNK_NAME) {
            if (p + 4 > end) {
                bad_block(ctx, blk, "truncated %s block", type);
                return -1;
            }
            name_len_lw = read_be32(p);
            p += 4;
            if (p + (unsigned long)name_len_lw * 4 > end || name_len_lw > 0x3FFFFFFFUL) {
                bad_block(ctx, blk, "truncated %s block", type);
                return -1;
            }
            get_name(ctx, name_len_lw, (unsigned char *)ctx->sec_name, &p, end);
            *offset = (unsigned long)(p - data);
            continue;
        }

        if (type == HUNK_DEBUG) {
            if (p + 4 > end) {
                bad_block(ctx, blk, "truncated %s block", type);
                return -1;
            }
            name_len_lw = read_be32(p);
            if (p + 4 + (unsigned long)name_len_lw * 4 > end || name_len_lw > 0x3FFFFFFFUL) {
                bad_block(ctx, blk, "truncated %s block", type);
                return -1;
            }
            p += 4 + (unsigned long)name_len_lw * 4;
            *offset = (unsigned long)(p - data);
            continue;
        }

        if ((type & 0x3FFFFFFFUL) != HUNK_CODE && (type & 0x3FFFFFFFUL) != HUNK_DATA
            && (type & 0x3FFFFFFFUL) != HUNK_BSS) {
            *offset = (unsigned long)(blk - data);
            return 0;
        }
        if ((type & 0xC0000000UL) == 0xC0000000UL) {
            alink_error_at(ctx, read_where(ctx, blk),
                "%s with an extended memory type is not supported",
                alink_hunk_type_name(type & 0x3FFFFFFFUL));
            return -1;
        }

        if (ctx->hunk_cnt >= ctx->hunks_per_unit) {
            alink_error_at(ctx, read_where(ctx, blk),
                "unit has more than %u hunks", (unsigned)ctx->hunks_per_unit);
            return -1;
        }

        sec = get_section(ctx, (type & 0xFFFF), ctx->sec_name,
                          type & 0xC0000000UL);
        if (!sec) {
            alink_error(ctx, "out of memory");
            return -1;
        }

        if (p + 4 > end) {
            bad_block(ctx, blk, "truncated %s header", type);
            return -1;
        }
        hunk_size_lw = read_be32(p);
        p += 4;
        hunk_size = hunk_size_lw * 4;

        hunk = (struct Hunk *)alink_alloc_clear(ctx, sizeof(struct Hunk));
        if (!hunk) {
            alink_error(ctx, "out of memory");
            return -1;
        }
        hunk->hunk_section = sec;
        hunk->data_size = hunk_size;
        hunk->unit_struct = unit;
        if (sec->hunk_tail) {
            sec->hunk_tail->next = hunk;
            sec->hunk_tail = hunk;
        } else {
            sec->hunk_head = sec->hunk_tail = hunk;
        }
        sec->sec_size += hunk_size;

        in_hunk = 1;
        /* Mask HUNKF_CHIP/FAST: a chip BSS hunk carries no data either */
        if ((type & 0x3FFFFFFFUL) != HUNK_BSS && hunk_size > 0) {
            if (hunk_size_lw > 0x3FFFFFFFUL || hunk_size > (unsigned long)(end - p)) {
                alink_error_at(ctx, read_where(ctx, blk),
                    "%s says %lu bytes but only %lu remain in the file",
                    alink_hunk_type_name(type), hunk_size, (unsigned long)(end - p));
                return -1;
            }
            hunk->hunk_data = (unsigned char *)alink_alloc(ctx, hunk_size);
            if (!hunk->hunk_data) {
                alink_error(ctx, "out of memory (%lu bytes for %s)", hunk_size,
                    read_where(ctx, (const unsigned char *)0));
                return -1;
            }
            memcpy(hunk->hunk_data, p, (size_t)hunk_size);
            p += hunk_size;
        }

        p = parse_hunk_blocks(ctx, hunk, p, end);
        if (!p)
            return -1;
        in_hunk = 0;

        idx = (int)ctx->hunk_cnt;
        ctx->unit_info_hunk[idx] = hunk;
        ctx->unit_info_sec[idx] = sec;
        ctx->hunk_cnt++;

        *offset = (unsigned long)(p - data);
    }
    in_hunk = 0;
    if (p < end) {
        alink_warning(ctx, "%s: %lu stray byte(s) at end of file ignored",
            read_where(ctx, p), (unsigned long)(end - p));
    }
    *offset = size;
    return 0;
}

/*
 * Hunk-relative relocations name a hunk of the same unit by number; check
 * them once the unit's hunk count is known.
 */
static int check_reloc_hunks(struct LinkerContext *ctx, struct Unit *unit)
{
    static const unsigned long kinds[6] = {
        HUNK_RELOC32, HUNK_RELOC16, HUNK_RELOC8, HUNK_DREL32, HUNK_DREL16, HUNK_DREL8
    };
    struct Hunk *h;
    unsigned char *rp;
    unsigned long count;
    unsigned long hn;
    int i;
    int k;

    for (i = 0; i < unit->num_hunks; i++) {
        h = unit->hunk_ptr[i];
        for (k = 0; k < 6; k++) {
            switch (k) {
            case 0: rp = h->hunk_reloc32; break;
            case 1: rp = h->hunk_reloc16; break;
            case 2: rp = h->hunk_reloc8; break;
            case 3: rp = h->hunk_reloc32d; break;
            case 4: rp = h->hunk_reloc16d; break;
            default: rp = h->hunk_reloc8d; break;
            }
            if (!rp)
                continue;
            for (;;) {
                count = read_be32(rp);
                if (count == 0)
                    break;
                hn = read_be32(rp + 4);
                if (hn >= (unsigned long)unit->num_hunks) {
                    alink_error_at(ctx, alink_hunk_where(h, 0, 0),
                        "%s refers to hunk %lu, but the unit has %d hunk%s",
                        alink_hunk_type_name(kinds[k]), hn, unit->num_hunks,
                        unit->num_hunks == 1 ? "" : "s");
                    return -1;
                }
                rp += 8 + count * 4;
            }
        }
    }
    return 0;
}

static int add_xdef(struct LinkerContext *ctx, struct Unit *unit,
    struct Section *sec, unsigned char *xdef_ptr)
{
    unsigned long name_len_lw;
    unsigned long chain_len_lw;
    unsigned int hash;
    unsigned int bucket;
    struct XDEF *xdef;
    struct XDEF *chain;
    unsigned long len_bytes;
    const unsigned char *a;
    const unsigned char *b;
    int cmp;
    unsigned char type_byte;
    unsigned long existing_size;
    unsigned long new_size;
    unsigned char *val_ptr;

    name_len_lw = (read_be32(xdef_ptr) & 0x00FFFFFFUL);
    if (name_len_lw == 0)
        return 0;
    type_byte = (unsigned char)((read_be32(xdef_ptr) >> 24) & 0x7F);
    hash = symbol_hash(xdef_ptr + 4, (unsigned int)name_len_lw);
    bucket = hash & (unsigned int)ctx->hash_tab_mask;
    chain = ctx->xdef_hash_tab[bucket];
    while (chain) {
        chain_len_lw = read_be32(chain->xdef_ptr) & 0x00FFFFFFUL;
        len_bytes = chain_len_lw * 4;
        if (len_bytes == (unsigned long)name_len_lw * 4) {
            a = xdef_ptr + 4;
            b = chain->xdef_ptr + 4;
            for (cmp = 0; len_bytes > 0 && *a == *b; len_bytes--, a++, b++)
                ;
            if (len_bytes == 0) {
                if (type_byte == EXT_COMMON) {
                    val_ptr = chain->xdef_ptr + 4 + (unsigned long)name_len_lw * 4;
                    existing_size = read_be32(val_ptr);
                    new_size = read_be32(xdef_ptr + 4 + name_len_lw * 4);
                    if (new_size > existing_size)
                        write_be32(val_ptr, new_size);
                    return 0;
                }
                if (!ctx->lib_unit) {
                    /* Reported, not fatal: keep reading so every clash shows. */
                    alink_error_at(ctx, read_where(ctx, (const unsigned char *)0),
                        "symbol '%s' is already defined in %s%s%s%s",
                        alink_symname(xdef_ptr),
                        chain->xdef_unit && chain->xdef_unit->obj_name
                            ? chain->xdef_unit->obj_name : "the linker",
                        chain->xdef_unit && chain->xdef_unit->from_lib ? "(" : "",
                        chain->xdef_unit && chain->xdef_unit->from_lib
                            ? chain->xdef_unit->name : "",
                        chain->xdef_unit && chain->xdef_unit->from_lib ? ")" : "");
                    return 0;
                }
                /*
                 * Libraries are searched in the order given, as Blink
                 * does: the first definition stays.  (Prepending this one
                 * let a later math.lib shadow crt/ac_ieee.lib.)
                 */
                return 0;
            }
        }
        chain = chain->next;
    }
    xdef = (struct XDEF *)alink_alloc(ctx, sizeof(struct XDEF));
    if (!xdef) {
        alink_error(ctx, "out of memory");
        return -1;
    }
    xdef->next = ctx->xdef_hash_tab[bucket];
    xdef->xdef_unit = unit;
    xdef->xdef_sec = sec;
    xdef->xdef_ptr = xdef_ptr;
    ctx->xdef_hash_tab[bucket] = xdef;
    return 0;
}

static int add_xref(struct LinkerContext *ctx, struct Hunk *hunk,
    unsigned char *xref_ptr, unsigned char ref_type)
{
    struct XREF *xref;

    xref = (struct XREF *)alink_alloc(ctx, sizeof(struct XREF));
    if (!xref) {
        alink_error(ctx, "out of memory");
        return -1;
    }
    xref->next = (struct XREF *)0;
    xref->xref_xdef = (struct XDEF *)0;
    xref->xref_hunk = hunk;
    xref->xref_ptr = xref_ptr;
    xref->xref_type = ref_type;
    xref->overlay_index = -1;
    if (ctx->xref_list_tail) {
        ctx->xref_list_tail->next = xref;
        ctx->xref_list_tail = xref;
    } else {
        ctx->xref_list = ctx->xref_list_tail = xref;
    }
    return 0;
}

static int load_file(struct LinkerContext *ctx, const char *path,
    unsigned char **data_out, unsigned long *size_out)
{
    FILE *f;
    long fsize;
    unsigned long size;
    unsigned char *data;

    f = fopen(path, "rb");
    if (!f) {
        alink_error(ctx, "cannot open '%s': %s", path, strerror(errno));
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (fsize = ftell(f)) < 0) {
        alink_error(ctx, "cannot read '%s': %s", path, strerror(errno));
        fclose(f);
        return -1;
    }
    size = (unsigned long)fsize;
    if (size == 0) {
        alink_error(ctx, "'%s' is empty (did the assembler fail?)", path);
        fclose(f);
        return -1;
    }
    if (size > 0x7FFFFFFFUL) {
        alink_error(ctx, "'%s' is too large", path);
        fclose(f);
        return -1;
    }
    rewind(f);
    data = (unsigned char *)alink_alloc(ctx, size);
    if (!data) {
        alink_error(ctx, "out of memory reading '%s' (%lu bytes)", path, size);
        fclose(f);
        return -1;
    }
    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        alink_error(ctx, "cannot read '%s': %s", path,
            ferror(f) ? strerror(errno) : "file shorter than expected");
        fclose(f);
        return -1;
    }
    fclose(f);
    *data_out = data;
    *size_out = size;
    return 0;
}

/*
 * Indexed libraries (HUNK_LIB + HUNK_INDEX, as written by SAS/C's oml).
 * HUNK_LIB holds the hunks of every unit back to back, without
 * HUNK_UNIT/HUNK_NAME and without symbol definitions; HUNK_INDEX holds
 * a string table, then for each unit its name, the offset of its first
 * hunk and, per hunk, its name, references and definitions.  Rewrite
 * the file as ordinary units, with the definitions as a HUNK_EXT block
 * at the end of each hunk, so the normal reader handles the rest.
 */
#define LX_HUNK_RELRELOC32   1021
#define LX_HUNK_ABSRELOC16   1022

struct lx_out {
    unsigned char  *buf;        /* NULL: only count */
    unsigned long   pos;
};

static unsigned long lx_rd16(const unsigned char *p)
{
    return ((unsigned long) p[0] << 8) | p[1];
}

static void lx_put32(struct lx_out *x, unsigned long v)
{
    if (x->buf != NULL) {
        x->buf[x->pos] = (unsigned char) (v >> 24);
        x->buf[x->pos + 1] = (unsigned char) (v >> 16);
        x->buf[x->pos + 2] = (unsigned char) (v >> 8);
        x->buf[x->pos + 3] = (unsigned char) v;
    }
    x->pos += 4;
}

static void lx_copy(struct lx_out *x, const unsigned char *p, unsigned long n)
{
    if (x->buf != NULL)
        memcpy(x->buf + x->pos, p, (size_t) n);
    x->pos += n;
}

/* A name as a longword count (with type in the top byte) and padded text */
static void lx_name(struct lx_out *x, unsigned long type, const char *s)
{
    unsigned long n, lw, k;

    n = (unsigned long) strlen(s);
    lw = (n + 3) / 4;
    lx_put32(x, (type << 24) | lw);
    if (x->buf != NULL)
        for (k = 0; k < lw * 4; k++)
            x->buf[x->pos + k] = (unsigned char) (k < n ? s[k] : 0);
    x->pos += lw * 4;
}

/* Offset just past the hunk block at off, or 0 if it is bad or unknown */
static unsigned long lx_skip_block(const unsigned char *d, unsigned long size,
    unsigned long off)
{
    unsigned long type, n, t;

#define LX_NEED(k) do { if (off + (k) > size) return 0; } while (0)
    LX_NEED(4);
    type = read_be32(d + off) & 0x3FFFFFFFUL;
    off += 4;
    switch (type) {
    case HUNK_NAME:
    case HUNK_DEBUG:
        LX_NEED(4);
        n = read_be32(d + off);
        if (n > size / 4)
            return 0;
        off += 4 + n * 4;
        break;
    case HUNK_CODE:
    case HUNK_DATA:
    case HUNK_BSS:
        LX_NEED(4);
        n = read_be32(d + off);
        off += 4;
        if ((n & 0xC0000000UL) == 0xC0000000UL)
            off += 4;
        n &= 0x3FFFFFFFUL;
        if (type != HUNK_BSS) {
            if (n > size / 4)
                return 0;
            off += n * 4;
        }
        break;
    case HUNK_RELOC32:
    case HUNK_RELOC16:
    case HUNK_RELOC8:
    case HUNK_DREL32:
    case HUNK_DREL16:
    case HUNK_DREL8:
    case LX_HUNK_RELRELOC32:
    case LX_HUNK_ABSRELOC16:
        for (;;) {
            LX_NEED(4);
            n = read_be32(d + off);
            off += 4;
            if (n == 0)
                break;
            if (n > size / 4)
                return 0;
            off += 4 + n * 4;
        }
        break;
    case HUNK_RELOC32SHORT:
        for (;;) {
            LX_NEED(2);
            n = lx_rd16(d + off);
            off += 2;
            if (n == 0)
                break;
            off += 2 + n * 2;
        }
        if (off & 2)
            off += 2;
        break;
    case HUNK_EXT:
    case HUNK_SYMBOL:
        for (;;) {
            LX_NEED(4);
            t = read_be32(d + off);
            off += 4;
            if (t == 0)
                break;
            off += (t & 0xFFFFFFUL) * 4;
            t >>= 24;
            if (type == HUNK_SYMBOL || t < 128)
                off += 4;               /* value */
            else {
                if (t == EXT_COMMON || t == EXT_RELCOMMON
                    || (t >= 208 && t <= 210))
                    off += 4;           /* common size */
                LX_NEED(4);
                n = read_be32(d + off);
                if (n > size / 4)
                    return 0;
                off += 4 + n * 4;
            }
        }
        break;
    case HUNK_END:
        break;
    default:
        return 0;
    }
#undef LX_NEED
    return off <= size ? off : 0;
}

/* Name at offset o of the index string table, or NULL if out of range */
static const char *lx_str(const unsigned char *tab, unsigned long tabsize,
    unsigned long o)
{
    unsigned long k;

    for (k = o; k < tabsize; k++)
        if (tab[k] == 0)
            return (const char *) tab + o;
    return NULL;
}

/* Write a hunk's index definitions as HUNK_EXT entries; 0 on error */
static int lx_defs(struct LinkerContext *ctx, const char *path,
    const unsigned char *tab, unsigned long tabsize,
    const unsigned char *defs, unsigned long ndef, struct lx_out *x)
{
    unsigned long k, val, type;
    const char *name;

    for (k = 0; k < ndef; k++) {
        name = lx_str(tab, tabsize, lx_rd16(defs + k * 6));
        if (name == NULL) {
            alink_error(ctx, "%s: corrupt indexed library (HUNK_INDEX)", path);
            return 0;
        }
        val = lx_rd16(defs + k * 6 + 2);
        type = lx_rd16(defs + k * 6 + 4);
        if ((type & 0xBF) == EXT_ABS) {
            /* 24-bit absolute value: bits 16-23 in the type's high byte */
            val |= (type & 0xFF00UL) << 8;
            if (type & 0x40)
                val |= 0xFF000000UL;
            type = EXT_ABS;
        }
        else if (type != EXT_DEF) {
            alink_error(ctx, "%s: symbol '%s' has unsupported index type %lu",
                path, name, type);
            return 0;
        }
        lx_name(x, type, name);
        lx_put32(x, val);
    }
    return 1;
}

/*
 * Convert one HUNK_LIB/HUNK_INDEX pair at off.  Returns the offset past
 * the HUNK_INDEX, or 0 with an error reported.
 */
static unsigned long lx_convert(struct LinkerContext *ctx, const char *path,
    const unsigned char *d, unsigned long size, unsigned long off,
    struct lx_out *x)
{
    const unsigned char *lib, *ip, *iend, *tab, *defs;
    unsigned long liblen, idxlen, tabsize, hoff, next, nh, h, nref, ndef;
    unsigned long type;
    int ext;
    const char *name;

    if (off + 8 > size)
        goto bad;
    liblen = read_be32(d + off + 4);
    if (liblen > (size - off - 8) / 4)
        goto bad;
    liblen *= 4;
    lib = d + off + 8;
    off += 8 + liblen;
    if (off + 8 > size || read_be32(d + off) != HUNK_INDEX) {
        alink_error(ctx, "%s: HUNK_LIB is not followed by HUNK_INDEX", path);
        return 0;
    }
    idxlen = read_be32(d + off + 4);
    if (idxlen > (size - off - 8) / 4)
        goto bad;
    ip = d + off + 8;
    iend = ip + idxlen * 4;
    off += 8 + idxlen * 4;
    if (ip + 2 > iend)
        goto bad;
    tabsize = lx_rd16(ip);
    tab = ip + 2;
    ip += 2 + tabsize;
    if (ip > iend)
        goto bad;
    while (ip + 6 <= iend) {
        name = lx_str(tab, tabsize, lx_rd16(ip));
        hoff = lx_rd16(ip + 2) * 4;
        nh = lx_rd16(ip + 4);
        ip += 6;
        if (name == NULL)
            goto bad;
        if (nh == 0)
            continue;
        lx_put32(x, HUNK_UNIT);
        lx_name(x, 0, name);
        for (h = 0; h < nh; h++) {
            if (ip + 8 > iend)
                goto bad;
            name = lx_str(tab, tabsize, lx_rd16(ip));
            nref = lx_rd16(ip + 6);
            ip += 8 + nref * 2;
            if (name == NULL || ip + 2 > iend)
                goto bad;
            ndef = lx_rd16(ip);
            defs = ip + 2;
            ip = defs + ndef * 6;
            if (ip > iend)
                goto bad;
            if (name[0] != '\0') {
                lx_put32(x, HUNK_NAME);
                lx_name(x, 0, name);
            }
            /*
             * Copy the hunk's blocks up to its HUNK_END.  The definitions
             * join the hunk's HUNK_EXT (its references) if it has one, as
             * a hunk may hold only one.
             */
            ext = 0;
            for (;;) {
                if (hoff + 4 > liblen)
                    goto bad;
                type = read_be32(lib + hoff) & 0x3FFFFFFFUL;
                if (type == HUNK_END)
                    break;
                next = lx_skip_block(lib, liblen, hoff);
                if (next == 0)
                    goto bad;
                if (type == HUNK_EXT && ndef > 0 && !ext) {
                    lx_copy(x, lib + hoff, next - hoff - 4);  /* no end 0 */
                    if (!lx_defs(ctx, path, tab, tabsize, defs, ndef, x))
                        return 0;
                    lx_put32(x, 0);
                    ext = 1;
                }
                else
                    lx_copy(x, lib + hoff, next - hoff);
                hoff = next;
            }
            hoff += 4;
            if (ndef > 0 && !ext) {
                lx_put32(x, HUNK_EXT);
                if (!lx_defs(ctx, path, tab, tabsize, defs, ndef, x))
                    return 0;
                lx_put32(x, 0);
            }
            lx_put32(x, HUNK_END);
        }
    }
    return off;
bad:
    alink_error(ctx, "%s: corrupt indexed library (HUNK_LIB/HUNK_INDEX)", path);
    return 0;
}

/* Rewrite an indexed library in *data as plain units (see above) */
static int lx_expand(struct LinkerContext *ctx, const char *path,
    unsigned char **data, unsigned long *size)
{
    struct lx_out x;
    unsigned long off;
    int pass;

    x.buf = NULL;
    for (pass = 0; pass < 2; pass++) {
        x.pos = 0;
        off = 0;
        while (off + 4 <= *size) {
            if (read_be32(*data + off) != HUNK_LIB) {
                lx_copy(&x, *data + off, *size - off);  /* plain units */
                break;
            }
            off = lx_convert(ctx, path, *data, *size, off, &x);
            if (off == 0)
                return -1;
        }
        if (pass == 0) {
            x.buf = (unsigned char *) alink_alloc(ctx, x.pos > 0 ? x.pos : 4);
            if (x.buf == NULL) {
                alink_error(ctx, "out of memory reading '%s'", path);
                return -1;
            }
        }
    }
    *data = x.buf;
    *size = x.pos;
    return 0;
}

/* Explain a file whose first longword is not an object/library header. */
static void not_an_object(struct LinkerContext *ctx, const char *path,
    unsigned long type, unsigned long offset)
{
    if (offset == 0 && type == HUNK_HEADER)
        alink_error(ctx, "'%s' is an executable, not an object file or library", path);
    else if (offset == 0)
        alink_error(ctx, "'%s' is not an Amiga object file or library "
            "(starts with $%08lX, expected HUNK_UNIT $000003E7)", path, type);
    else
        alink_error(ctx, "%s, offset $%lX: unexpected %s (expected HUNK_UNIT)",
            path, offset, alink_hunk_type_name(type));
}

int read_units(struct LinkerContext *ctx, char **paths, const int *node_indices, int npaths)
{
    int i;
    int node;
    int is_lib;
    size_t plen;
    unsigned char *data;
    unsigned long size;
    unsigned long offset;
    unsigned long type;
    unsigned long name_len_lw;
    unsigned long count;
    unsigned long nalloc;
    struct Unit *unit;
    int j;
    struct ObjectFile *ob;
    int ret;
    char *path;

    ctx->unit_info_hunk = (struct Hunk **)alink_alloc_clear(ctx,
        (unsigned long)ctx->hunks_per_unit * sizeof(struct Hunk *));
    ctx->unit_info_sec = (struct Section **)alink_alloc_clear(ctx,
        (unsigned long)ctx->hunks_per_unit * sizeof(struct Section *));
    if (!ctx->unit_info_hunk || !ctx->unit_info_sec) {
        alink_error(ctx, "out of memory");
        return -1;
    }

    for (i = 0; i < npaths; i++) {
        node = (node_indices != (const int *)0) ? node_indices[i] : -1;

        if (load_file(ctx, paths[i], &data, &size) != 0)
            return -1;
        if (size >= 4 && read_be32(data) == HUNK_LIB
            && lx_expand(ctx, paths[i], &data, &size) != 0)
            return -1;
        /*
         * Keep our own copy of the name: with-file tokens are freed once
         * the inputs are read, but units are named in later messages.
         */
        path = (char *)alink_alloc(ctx, (unsigned long)strlen(paths[i]) + 1);
        if (!path) {
            alink_error(ctx, "out of memory");
            return -1;
        }
        strcpy(path, paths[i]);
        if (ctx->verbose && !ctx->quiet)
            alink_note(ctx, "%s", paths[i]);
        ob = (struct ObjectFile *)alink_alloc(ctx, sizeof(struct ObjectFile));
        if (!ob) {
            alink_error(ctx, "out of memory");
            return -1;
        }
        plen = strlen(paths[i]);
        is_lib = 0;
        if (plen >= 2 && paths[i][plen - 1] == 'o' && paths[i][plen - 2] == '.')
            is_lib = 0;
        else if (plen >= 4 && paths[i][plen - 1] == 'j' && paths[i][plen - 2] == 'b'
            && paths[i][plen - 3] == 'o' && paths[i][plen - 4] == '.')
            is_lib = 0;
        else
            is_lib = 1;
        for (j = 0; j < ctx->n_lib_paths; j++)
            if (ctx->lib_paths[j] == paths[i])
                is_lib = 1;
        ob->next = ctx->objects;
        ob->data = data;
        ob->size = size;
        ob->path = path;
        ctx->objects = ob;
        ctx->obj_name = path;
        ctx->lib_unit = is_lib;
        ctx->active_unit = (struct Unit *)0;
        obj_base = data;
        in_hunk = 0;

        offset = 0;
        while (offset + 4 <= size) {
            type = read_be32(data + offset);
            if (type == HUNK_LIB) {
                if (offset == 0) {
                    is_lib = 1;
                    ctx->lib_unit = 1;
                }
                offset += 4;
                continue;
            }
            if (type == HUNK_INDEX) {
                offset += 4;
                if (offset + 4 <= size) {
                    count = read_be32(data + offset);
                    offset += 4;
                    for (j = 0; (unsigned long)j < count && offset + 4 <= size; j++) {
                        name_len_lw = read_be32(data + offset);
                        offset += 4;
                        if (offset + name_len_lw * 4 + 4 > size)
                            break;
                        offset += name_len_lw * 4 + 4;
                    }
                }
                continue;
            }
            if (type != HUNK_UNIT) {
                if (type == ALINK_PHX_MAGIC)
                    break;
                not_an_object(ctx, path, type, offset);
                return -1;
            }
            offset += 4;
            if (offset + 4 > size) {
                bad_block(ctx, data + offset - 4, "truncated %s header", HUNK_UNIT);
                return -1;
            }
            name_len_lw = read_be32(data + offset);
            if (name_len_lw > (size - offset - 4) / 4) {
                bad_block(ctx, data + offset - 4, "truncated %s name", HUNK_UNIT);
                return -1;
            }
            offset += 4 + name_len_lw * 4;

            unit = (struct Unit *)alink_alloc_clear(ctx, sizeof(struct Unit));
            if (!unit) {
                alink_error(ctx, "out of memory");
                return -1;
            }
            unit->next = ctx->units;
            unit->select = is_lib ? 0 : 1;  /* libraries: select by refs */
            unit->from_lib = is_lib;
            unit->overlay_node = node;
            unit->obj_name = path;
            unit->name = unit->name_buffer;
            if (name_len_lw > 0 && name_len_lw * 4 < ALINK_SECNAMESZ) {
                memcpy(unit->name_buffer, data + offset - name_len_lw * 4,
                    (size_t)(name_len_lw * 4));
                unit->name_buffer[name_len_lw * 4] = '\0';
            }
            ctx->units = unit;
            ctx->active_unit = unit;

            ret = add_unit_inner(ctx, data, size, &offset);
            if (ret < 0)
                return -1;

            unit->num_hunks = (int)ctx->hunk_cnt;
            nalloc = unit->num_hunks > 0 ? (unsigned long)unit->num_hunks : 1UL;
            unit->hunk_ptr = (struct Hunk **)alink_alloc(ctx, nalloc * sizeof(struct Hunk *));
            unit->hunk_sec = (struct Section **)alink_alloc(ctx, nalloc * sizeof(struct Section *));
            unit->hunk_offset = (unsigned long *)alink_alloc_clear(ctx,
                nalloc * sizeof(unsigned long));
            if (!unit->hunk_ptr || !unit->hunk_sec || !unit->hunk_offset) {
                alink_error(ctx, "out of memory");
                return -1;
            }
            for (j = 0; j < unit->num_hunks; j++) {
                unit->hunk_ptr[j] = ctx->unit_info_hunk[j];
                unit->hunk_sec[j] = ctx->unit_info_sec[j];
            }
            if (check_reloc_hunks(ctx, unit) != 0)
                return -1;
        }
        if (offset < size && offset + 4 > size)
            alink_warning(ctx, "%s: %lu stray byte(s) at end of file ignored",
                path, size - offset);
    }
    ctx->active_unit = (struct Unit *)0;
    obj_base = (const unsigned char *)0;
    return 0;
}
