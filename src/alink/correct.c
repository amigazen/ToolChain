/*
 * Relocation and XREF resolution (Correction).
 * C89, standard library only.
 */
#include "alink.h"

unsigned long xdef_value(struct XDEF *xdef)
{
    unsigned char *p;
    unsigned long name_len_lw;

    p = xdef->xdef_ptr;
    name_len_lw = read_be32(p) & 0x00FFFFFFUL;
    return read_be32(p + 4 + name_len_lw * 4);
}

unsigned char xdef_type(struct XDEF *xdef)
{
    return (unsigned char)((read_be32(xdef->xdef_ptr) >> 24) & 0x7F);
}

static int xdef_is_abs(struct XDEF *xdef)
{
    return xdef_type(xdef) == EXT_ABS;
}

void set_xdef_value(struct XDEF *xdef, unsigned long value)
{
    unsigned char *p;
    unsigned long name_len_lw;

    p = xdef->xdef_ptr;
    name_len_lw = read_be32(p) & 0x00FFFFFFUL;
    write_be32(p + 4 + name_len_lw * 4, value);
}

/* The section _LinkerDB points into: __MERGED, else the first data/BSS. */
static struct Section *near_base_sec(struct LinkerContext *ctx)
{
    if (ctx->near_sec)
        return ctx->near_sec;
    if (ctx->data_bas_sec)
        return ctx->data_bas_sec;
    if (ctx->data_sections)
        return ctx->data_sections;
    return ctx->bss_sections;
}

void set_lnk_xdef(struct LinkerContext *ctx)
{
    struct Section *sec;
    struct XDEF *xdef;

    if (!ctx->data_bas_sec) {
        ctx->data_len_lw = 0;
        ctx->bss_len_lw = 0;
        sec = ctx->data_sections;
        if (sec)
            ctx->data_bas_sec = sec;
        while (sec) {
            ctx->data_len_lw += sec->sec_size / 4;
            sec = sec->next;
        }
        sec = ctx->bss_sections;
        while (sec) {
            ctx->bss_len_lw += sec->sec_size / 4;
            sec = sec->next;
        }
    }
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__DATA_BAS_\0\0", 3);
    if (xdef) {
        xdef->xdef_sec = ctx->data_bas_sec;
        set_xdef_value(xdef, 0);
    }
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__DATA_LEN_\0\0", 3);
    if (xdef)
        set_xdef_value(xdef, ctx->data_len_lw);
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__BSS_LEN_\0\0\0", 3);
    if (xdef)
        set_xdef_value(xdef, ctx->bss_len_lw);
    sec = near_base_sec(ctx);
    xdef = alink_find_xdef(ctx, (const unsigned char *)"_LinkerDB\0\0\0", 3);
    if (xdef && sec) {
        xdef->xdef_sec = sec;
        set_xdef_value(xdef, (unsigned long)NEAR_BIAS);
    }
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__BSSBAS", 2);
    if (xdef && sec) {
        xdef->xdef_sec = sec;
        set_xdef_value(xdef, ctx->near_bss_off);
    }
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__BSSLEN", 2);
    if (xdef)
        set_xdef_value(xdef, ctx->near_bss_len / 4);
    xdef = alink_find_xdef(ctx, (const unsigned char *)"__RESIDENT\0\0\0", 3);
    if (xdef)
        set_xdef_value(xdef, (unsigned long)(ctx->res_opt ? 1 : 0));
}

/* Address arithmetic is 32-bit: sign it the same on 32- and 64-bit hosts. */
static long s32(unsigned long v)
{
    v &= 0xFFFFFFFFUL;
    if (v & 0x80000000UL)
        return -(long)((~v & 0xFFFFFFFFUL) + 1UL);
    return (long)v;
}

/*
 * Range check for a patched field; reports and returns 0 when the value
 * does not fit.  what names the field, sym the symbol (or NULL).
 */
static int fits(struct LinkerContext *ctx, struct Hunk *h, unsigned long off,
    long v, long lo, long hi, const char *what, const char *sym)
{
    if (v >= lo && v <= hi)
        return 1;
    if (sym)
        alink_error_at(ctx, alink_hunk_where(h, off, 1),
            "%s to '%s' out of range (%ld, allowed %ld..%ld)", what, sym, v, lo, hi);
    else
        alink_error_at(ctx, alink_hunk_where(h, off, 1),
            "%s out of range (%ld, allowed %ld..%ld)", what, v, lo, hi);
    return 0;
}

/* Find jump-stub ref for (ref_hunk, ref_off); 0 if not found. */
static struct JumpStubRef *find_jump_stub(struct LinkerContext *ctx, struct Hunk *ref_hunk, unsigned long ref_off)
{
    struct JumpStubRef *jr;

    jr = ctx->jump_stub_refs;
    while (jr) {
        if (jr->ref_hunk == ref_hunk && jr->ref_off == ref_off)
            return jr;
        jr = jr->next;
    }
    return (struct JumpStubRef *)0;
}

void correction(struct LinkerContext *ctx)
{
    struct Unit *u;
    struct Hunk *h;
    unsigned char *data;
    unsigned char *rp;
    unsigned long count;
    unsigned long hunk_num;
    unsigned long target_sec_id;
    unsigned long target_offset;
    unsigned long my_offset;
    unsigned long patch_addr;
    int i;
    struct XREF *xref;
    struct XDEF *xdef;
    unsigned long name_len_lw;
    unsigned long value;
    unsigned long num_offsets;
    unsigned long off;
    unsigned char *patch;
    unsigned char *ext_p;
    struct XDEF *ovlymgr_xdef;
    unsigned long manager_addr;
    unsigned long stub_base;
    unsigned char *stub_data;
    unsigned long n_stubs;
    unsigned long idx;
    struct JumpStubRef *jr;
    long delta;
    struct JumpStubRef *jrc;
    struct Hunk *stub_hunk;
    unsigned long reloc_size;
    unsigned char *reloc_block;
    int n_per_stub;
    int pcrel;
    unsigned long base;
    struct Ref16Stub *st16;
    struct Ref16Stub *sc;

    u = ctx->units;
    while (u) {
        for (i = 0; i < u->num_hunks; i++) {
            h = u->hunk_ptr[i];
            data = h->hunk_data;
            my_offset = h->sec_base_offset;

            /*
             * HUNK_EXT XDEFs: add sec_base_offset to relocatable definitions.
             * This comes before the data check: a BSS hunk has no data, but
             * the symbols it defines still move with its place in the
             * merged section.
             */
            if (h->hunk_extern) {
                ext_p = h->hunk_extern;
                for (;;) {
                    value = read_be32(ext_p);
                    name_len_lw = value & 0x00FFFFFFUL;
                    ext_p += 4;
                    if (name_len_lw == 0)
                        break;
                    if (!(value & 0x80000000UL)) {
                        if ((value >> 24) == (unsigned long)EXT_DEF) {
                            patch = ext_p + name_len_lw * 4;
                            off = read_be32(patch) + my_offset;
                            write_be32(patch, off);
                        }
                        ext_p += name_len_lw * 4 + 4;
                    } else {
                        ext_p += name_len_lw * 4;
                        num_offsets = read_be32(ext_p);
                        ext_p += 4 + num_offsets * 4;
                    }
                }
            }

            if (!data)
                continue;


            /* RELOC32: add target section offset to each long at the given offsets */
            if (h->hunk_reloc32) {
                rp = h->hunk_reloc32;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    target_sec_id = u->hunk_sec[hunk_num]->section_id;
                    target_offset = u->hunk_offset[hunk_num];
                    write_be32(rp, target_sec_id);
                    rp += 4;
                    while (count--) {
                        off = read_be32(rp);
                        patch_addr = read_be32(data + off) + target_offset;
                        write_be32(data + off, patch_addr);
                        rp += 4;
                    }
                }
            }

            /* RELOC16: PC-relative word; same section inline, cross-section via stub */
            if (h->hunk_reloc16 && data) {
                rp = h->hunk_reloc16;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    rp += 4;
                    target_offset = u->hunk_offset[hunk_num];
                    while (count--) {
                        off = read_be32(rp);
                        rp += 4;
                        if (u->hunk_sec[hunk_num] == h->hunk_section
                            && (st16 = find_reloc16_stub(ctx, h, u->hunk_ptr[hunk_num],
                                    (short)((data[off] << 8) | (unsigned char)data[off + 1])))
                                != (struct Ref16Stub *)0
                            && st16->stub_hunk->hunk_data) {
                            /* out of reach: through the ALV after this hunk */
                            st16->stub_hunk->hunk_data[st16->stub_off + 0] = 0x4E;
                            st16->stub_hunk->hunk_data[st16->stub_off + 1] = (unsigned char)0xF9;
                            write_be32(st16->stub_hunk->hunk_data + st16->stub_off + 2,
                                (unsigned long)((long)target_offset + st16->tgt_off));
                            delta = (long)(st16->stub_hunk->sec_base_offset + st16->stub_off)
                                - (long)my_offset - (long)off;
                            fits(ctx, h, off, delta, -32768L, 32767L,
                                "16-bit PC-relative reference to ALV stub", (const char *)0);
                            data[off] = (unsigned char)((unsigned long)delta >> 8);
                            data[off + 1] = (unsigned char)delta;
                        } else if (u->hunk_sec[hunk_num] == h->hunk_section) {
                            /* 68k d16 base is the extension word itself (the field). */
                            delta = (long)target_offset - (long)my_offset - (long)off;
                            delta += (short)((data[off] << 8) | (unsigned char)data[off + 1]);
                            fits(ctx, h, off, delta, -32768L, 32767L,
                                "16-bit PC-relative reference (HUNK_RELOC16)", (const char *)0);
                            data[off] = (unsigned char)((unsigned long)delta >> 8);
                            data[off + 1] = (unsigned char)delta;
                        } else {
                            jr = find_jump_stub(ctx, h, off);
                            if (jr && jr->stub_hunk && jr->stub_hunk->hunk_data) {
                                delta = (long)(jr->stub_hunk->sec_base_offset + jr->stub_off)
                                    - (long)my_offset - (long)off;
                                delta += (short)((data[off] << 8) | (unsigned char)data[off + 1]);
                                fits(ctx, h, off, delta, -32768L, 32767L,
                                    "16-bit PC-relative reference to jump stub", (const char *)0);
                                data[off] = (unsigned char)((unsigned long)delta >> 8);
                                data[off + 1] = (unsigned char)delta;
                                jr->stub_hunk->hunk_data[jr->stub_off + 0] = 0x4E;
                                jr->stub_hunk->hunk_data[jr->stub_off + 1] = (unsigned char)0xF9;
                                write_be32(jr->stub_hunk->hunk_data + jr->stub_off + 2, target_offset);
                            } else {
                                alink_error_at(ctx, alink_hunk_where(h, off, 1),
                                    "16-bit PC-relative reference to hunk %lu, which went to "
                                    "another section (no jump stub)", hunk_num);
                            }
                        }
                    }
                }
            }

            /* RELOC8: PC-relative byte; same section inline, cross-section via stub */
            if (h->hunk_reloc8 && data) {
                rp = h->hunk_reloc8;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    rp += 4;
                    target_offset = u->hunk_offset[hunk_num];
                    while (count--) {
                        off = read_be32(rp);
                        rp += 4;
                        if (u->hunk_sec[hunk_num] == h->hunk_section) {
                            delta = (long)target_offset - (long)my_offset - (long)off - 1;
                            delta += (signed char)data[off];
                            fits(ctx, h, off, delta, -128L, 127L,
                                "8-bit PC-relative reference (HUNK_RELOC8)", (const char *)0);
                            data[off] = (unsigned char)(delta & 0xFF);
                        } else {
                            jr = find_jump_stub(ctx, h, off);
                            if (jr && jr->stub_hunk && jr->stub_hunk->hunk_data) {
                                delta = (long)(jr->stub_hunk->sec_base_offset + jr->stub_off)
                                    - (long)my_offset - (long)off - 1;
                                delta += (signed char)data[off];
                                fits(ctx, h, off, delta, -128L, 127L,
                                    "8-bit PC-relative reference to jump stub", (const char *)0);
                                data[off] = (unsigned char)(delta & 0xFF);
                                jr->stub_hunk->hunk_data[jr->stub_off + 0] = 0x4E;
                                jr->stub_hunk->hunk_data[jr->stub_off + 1] = (unsigned char)0xF9;
                                write_be32(jr->stub_hunk->hunk_data + jr->stub_off + 2, target_offset);
                            } else {
                                alink_error_at(ctx, alink_hunk_where(h, off, 1),
                                    "8-bit PC-relative reference to hunk %lu, which went to "
                                    "another section (no jump stub)", hunk_num);
                            }
                        }
                    }
                }
            }

            /* DREL32: add target section offset to long (data-relative) */
            if (h->hunk_reloc32d && data) {
                rp = h->hunk_reloc32d;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    target_offset = u->hunk_offset[hunk_num];
                    write_be32(rp, u->hunk_sec[hunk_num]->section_id);
                    rp += 4;
                    while (count--) {
                        off = read_be32(rp);
                        patch_addr = read_be32(data + off) + target_offset;
                        write_be32(data + off, patch_addr);
                        rp += 4;
                    }
                }
            }

            /* DREL16: add target section offset to big-endian word (data-relative) */
            if (h->hunk_reloc16d && data) {
                unsigned long v16;
                rp = h->hunk_reloc16d;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    target_sec_id = u->hunk_sec[hunk_num]->section_id;
                    target_offset = u->hunk_offset[hunk_num];
                    write_be32(rp, target_sec_id);
                    rp += 4;
                    if (count && u->hunk_sec[hunk_num] != near_base_sec(ctx))
                        alink_error_at(ctx, alink_hunk_where(h, read_be32(rp), 1),
                            "small-data (A4) reference to a hunk outside the "
                            "__MERGED data section (%s)", u->hunk_sec[hunk_num]->section_name);
                    while (count--) {
                        long d;

                        off = read_be32(rp);
                        rp += 4;
                        /* field: offset in the target hunk; result: from _LinkerDB */
                        v16 = ((unsigned long)(unsigned char)data[off] << 8) |
                              (unsigned long)(unsigned char)data[off + 1];
                        d = (long)v16 + (long)target_offset - NEAR_BIAS;
                        fits(ctx, h, off, d, -32768L, 32767L,
                            "small-data (A4) reference (HUNK_DREL16)", (const char *)0);
                        v16 = (unsigned long)d & 0xFFFFUL;
                        data[off] = (unsigned char)(v16 >> 8);
                        data[off + 1] = (unsigned char)v16;
                    }
                }
            }

            /* DREL8: add target section offset to byte (data-relative) */
            if (h->hunk_reloc8d && data) {
                unsigned long v8;
                rp = h->hunk_reloc8d;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    target_sec_id = u->hunk_sec[hunk_num]->section_id;
                    target_offset = u->hunk_offset[hunk_num];
                    write_be32(rp, target_sec_id);
                    rp += 4;
                    while (count--) {
                        off = read_be32(rp);
                        rp += 4;
                        v8 = ((unsigned long)(unsigned char)data[off]) + target_offset;
                        data[off] = (unsigned char)(v8 & 0xFFUL);
                    }
                }
            }
        }
        u = u->next;
    }

    /* Build RELOC32 blocks for jump-stub hunks so loader adds section base to stub target longword */
    jr = ctx->jump_stub_refs;
    while (jr) {
        stub_hunk = jr->stub_hunk;
        if (stub_hunk && !stub_hunk->hunk_reloc32) {
            n_per_stub = 0;
            jrc = ctx->jump_stub_refs;
            while (jrc) {
                if (jrc->stub_hunk == stub_hunk)
                    n_per_stub++;
                jrc = jrc->next;
            }
            if (n_per_stub > 0) {
                reloc_size = 4 + (unsigned long)n_per_stub * 12 + 4;
                reloc_block = (unsigned char *)alink_alloc(ctx, reloc_size);
                if (reloc_block) {
                    patch = reloc_block;
                    jrc = ctx->jump_stub_refs;
                    while (jrc) {
                        if (jrc->stub_hunk == stub_hunk && jrc->ref_hunk && jrc->ref_hunk->unit_struct) {
                            u = jrc->ref_hunk->unit_struct;
                            write_be32(patch, 1UL);
                            patch += 4;
                            write_be32(patch, u->hunk_sec[jrc->target_hunk_num]->section_id);
                            patch += 4;
                            write_be32(patch, jrc->stub_off + 2);
                            patch += 4;
                        }
                        jrc = jrc->next;
                    }
                    write_be32(patch, 0UL);
                    stub_hunk->hunk_reloc32 = reloc_block;
                }
            }
        }
        jr = jr->next;
    }

    /* Fill overlay stubs (JSR @ovlyMgr; DC.W index) and get stub base for overlay refs */
    stub_base = 0;
    if (ctx->overlay_stub_sec && ctx->overlay_stub_sec->hunk_head &&
        ctx->overlay_stub_sec->hunk_head->hunk_data) {
        ovlymgr_xdef = alink_find_xdef(ctx, (const unsigned char *)"@ovlyMgr", 2);
        if (!ovlymgr_xdef)
            ovlymgr_xdef = alink_find_xdef(ctx, (const unsigned char *)"_ovlyMgr", 2);
        if (ovlymgr_xdef) {
            manager_addr = xdef_value(ovlymgr_xdef);
            if (!xdef_is_abs(ovlymgr_xdef) && ovlymgr_xdef->xdef_sec && ovlymgr_xdef->xdef_sec->hunk_head)
                manager_addr += ovlymgr_xdef->xdef_sec->hunk_head->sec_base_offset;
            stub_base = ctx->overlay_stub_sec->hunk_head->sec_base_offset;
            stub_data = ctx->overlay_stub_sec->hunk_head->hunk_data;
            n_stubs = ctx->overlay_stub_sec->sec_size / 8;
            for (idx = 0; idx < n_stubs; idx++) {
                stub_data[idx * 8 + 0] = 0x4E;
                stub_data[idx * 8 + 1] = (unsigned char)0xB9;
                write_be32(stub_data + idx * 8 + 2, manager_addr);
                stub_data[idx * 8 + 6] = (unsigned char)(idx >> 8);
                stub_data[idx * 8 + 7] = (unsigned char)(idx & 0xFF);
            }
        }
    }

    /* XREF resolution: patch by ref type */
    xref = ctx->xref_list;
    while (xref) {
        xdef = xref->xref_xdef;
        if (xdef && xref->xref_hunk && xref->xref_hunk->hunk_data) {
            data = xref->xref_hunk->hunk_data;
            patch = xref->xref_ptr;
            name_len_lw = read_be32(patch) & 0x00FFFFFFUL;
            patch += 4 + name_len_lw * 4;
            num_offsets = read_be32(patch);
            patch += 4;
            if (xref->overlay_index >= 0 && stub_base != 0)
                value = stub_base + (unsigned long)xref->overlay_index * 8;
            else {
                value = xdef_value(xdef);
                if (!xdef_is_abs(xdef) && xdef->xdef_sec && xdef->xdef_sec->hunk_head)
                    value += xdef->xdef_sec->hunk_head->sec_base_offset;
            }
            /*
             * PC-relative kinds need the field's section-relative address
             * and a target in the same output section; the loader cannot
             * relocate a PC-relative field across hunks.
             */
            pcrel = (xref->xref_type == EXT_RELREF32 || xref->xref_type == EXT_REF16
                || xref->xref_type == EXT_REF8) && xref->overlay_index < 0
                && !xdef_is_abs(xdef);
            /* out of reach: through the ALV stub after the calling hunk */
            st16 = (xref->xref_type == EXT_REF16)
                ? find_ref16_stub(ctx, xref->xref_hunk, xdef) : (struct Ref16Stub *)0;
            if (st16 && st16->stub_hunk->hunk_data) {
                /* branches go to the stub; other fields are resolved directly */
                st16->stub_hunk->hunk_data[st16->stub_off + 0] = 0x4E;
                st16->stub_hunk->hunk_data[st16->stub_off + 1] = (unsigned char)0xF9;
                write_be32(st16->stub_hunk->hunk_data + st16->stub_off + 2, value);
            }
            else if (pcrel && xdef->xdef_sec != xref->xref_hunk->hunk_section) {
                alink_error_at(ctx, alink_hunk_where(xref->xref_hunk,
                        num_offsets ? read_be32(patch) : 0, num_offsets != 0),
                    "PC-relative reference to '%s', which is defined in another section (%s); "
                    "use 32-bit/far references or SMALLCODE",
                    alink_symname(xref->xref_ptr),
                    xdef->xdef_unit ? xdef->xdef_unit->obj_name : "?");
                xref = xref->next;
                continue;
            }
            base = xref->xref_hunk->sec_base_offset;
            for (off = 0; off < num_offsets; off++) {
                unsigned long addr = read_be32(patch + (unsigned long)off * 4);
                unsigned long pc = base + addr;
                switch (xref->xref_type) {
                case EXT_REF32:
                    /* Field holds the addend (sym+n); 0 for a plain ref. */
                    write_be32(data + addr, read_be32(data + addr) + value);
                    break;
                case EXT_RELREF32:
                    write_be32(data + addr, value - pc);
                    break;
                case EXT_REF16:
                case EXT_ABSREF16: {
                    unsigned long v16;

                    if (st16 && st16->stub_hunk->hunk_data) {
                        if (ref16_is_branch(xref->xref_hunk, addr)) {
                            v16 = st16->stub_hunk->sec_base_offset + st16->stub_off - pc;
                            fits(ctx, xref->xref_hunk, addr, s32(v16), -32768L, 32767L,
                                "16-bit PC-relative reference to ALV stub",
                                alink_symname(xref->xref_ptr));
                            data[addr] = (unsigned char)((v16 >> 8) & 0xFFUL);
                            data[addr + 1] = (unsigned char)v16;
                            break;
                        }
                        if (xdef->xdef_sec != xref->xref_hunk->hunk_section) {
                            alink_error_at(ctx, alink_hunk_where(xref->xref_hunk, addr, 1),
                                "PC-relative reference to '%s', which is defined in another "
                                "section (%s); use 32-bit/far references or SMALLCODE",
                                alink_symname(xref->xref_ptr),
                                xdef->xdef_unit ? xdef->xdef_unit->obj_name : "?");
                            break;
                        }
                    }
                    v16 = (xref->xref_type == EXT_ABSREF16)
                        ? (value & 0xFFFFUL)
                        : (value - pc) & 0xFFFFUL;
                    if (xref->xref_type == EXT_ABSREF16)
                        fits(ctx, xref->xref_hunk, addr, s32(value), -32768L, 65535L,
                            "16-bit absolute reference", alink_symname(xref->xref_ptr));
                    else
                        fits(ctx, xref->xref_hunk, addr, s32(value - pc), -32768L, 32767L,
                            "16-bit PC-relative reference", alink_symname(xref->xref_ptr));
                    data[addr] = (unsigned char)(v16 >> 8);
                    data[addr + 1] = (unsigned char)v16;
                    break;
                }
                case EXT_REF8:
                case EXT_ABSREF8: {
                    unsigned long v8 = (xref->xref_type == EXT_ABSREF8)
                        ? (value & 0xFFUL)
                        : (value - pc - 1) & 0xFFUL;  /* base = opcode + 2 */
                    if (xref->xref_type == EXT_ABSREF8)
                        fits(ctx, xref->xref_hunk, addr, s32(value), -128L, 255L,
                            "8-bit absolute reference", alink_symname(xref->xref_ptr));
                    else
                        fits(ctx, xref->xref_hunk, addr, s32(value - pc - 1), -128L, 127L,
                            "8-bit PC-relative reference", alink_symname(xref->xref_ptr));
                    data[addr] = (unsigned char)v8;
                    break;
                }
                case EXT_DEXT32:
                case EXT_DEXT16:
                case EXT_DEXT8:
                    if (xdef_is_abs(xdef)) {
                        /*
                         * Absolute symbol (e.g. an _LVO equate) used as a
                         * displacement: "jsr _LVOOpenLibrary(a6)" in
                         * amiga.lib's checkrexx.  Blink stores the value
                         * as is, with no A4 base.
                         */
                        value = xdef_value(xdef);
                        if (xref->xref_type == EXT_DEXT32) {
                            write_be32(data + addr, read_be32(data + addr) + value);
                        } else if (xref->xref_type == EXT_DEXT16) {
                            unsigned long w = ((unsigned long)data[addr] << 8) | data[addr + 1];
                            fits(ctx, xref->xref_hunk, addr,
                                (long)(short)w + s32(value), -32768L, 32767L,
                                "16-bit absolute displacement", alink_symname(xref->xref_ptr));
                            w = (w + value) & 0xFFFFUL;
                            data[addr] = (unsigned char)(w >> 8);
                            data[addr + 1] = (unsigned char)w;
                        } else {
                            data[addr] = (unsigned char)((data[addr] + value) & 0xFFUL);
                        }
                    } else if (xdef->xdef_sec) {
                        /* from _LinkerDB, which is NEAR_BIAS into the section */
                        unsigned long vo = xdef_value(xdef) - (unsigned long)NEAR_BIAS;
                        if (xdef->xdef_sec != near_base_sec(ctx)) {
                            alink_error_at(ctx, alink_hunk_where(xref->xref_hunk, addr, 1),
                                "small-data (A4) reference to '%s', which is not in the "
                                "__MERGED data section (declare it __far, or compile its "
                                "module with near data)", alink_symname(xref->xref_ptr));
                            break;
                        }
                        if (xref->xref_type == EXT_DEXT32) {
                            write_be32(data + addr, read_be32(data + addr) + vo);
                        } else if (xref->xref_type == EXT_DEXT16) {
                            value = ((unsigned long)data[addr] << 8) | data[addr + 1];
                            fits(ctx, xref->xref_hunk, addr,
                                (long)(short)value + s32(vo), -32768L, 32767L,
                                "small-data (A4) reference", alink_symname(xref->xref_ptr));
                            value = (value + vo) & 0xFFFFUL;
                            data[addr] = (unsigned char)(value >> 8);
                            data[addr + 1] = (unsigned char)value;
                        } else {
                            value = (unsigned long)(unsigned char)data[addr];
                            data[addr] = (unsigned char)((value + vo) & 0xFFUL);
                        }
                    }
                    break;
                default:
                    write_be32(data + addr, value);
                    break;
                }
            }
        }
        xref = xref->next;
    }

    /* RELOC32 for the ALV stubs' JMP.L targets, one block per stub hunk */
    for (st16 = ctx->ref16_stubs; st16; st16 = st16->next) {
        stub_hunk = st16->stub_hunk;
        if (!stub_hunk->hunk_data || stub_hunk->hunk_reloc32)
            continue;
        n_per_stub = 0;
        for (sc = ctx->ref16_stubs; sc; sc = sc->next)
            if (sc->stub_hunk == stub_hunk)
                n_per_stub++;
        reloc_block = (unsigned char *)alink_alloc(ctx,
            (unsigned long)n_per_stub * 12 + 4);
        if (!reloc_block)
            return;
        patch = reloc_block;
        for (sc = ctx->ref16_stubs; sc; sc = sc->next) {
            if (sc->stub_hunk != stub_hunk)
                continue;
            write_be32(patch, 1UL);
            write_be32(patch + 4, sc->xdef ? sc->xdef->xdef_sec->section_id
                : sc->tgt_hunk->hunk_section->section_id);
            write_be32(patch + 8, sc->stub_off + 2);
            patch += 12;
        }
        write_be32(patch, 0UL);
        stub_hunk->hunk_reloc32 = reloc_block;
    }
}
