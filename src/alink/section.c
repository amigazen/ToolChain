/*
 * Section and unit layout: KillUnselected, KillZeroSecs, CalcHunkOffsets.
 * C89, standard library only.
 */
#include <string.h>
#include "alink.h"

void kill_unselected(struct LinkerContext *ctx)
{
    struct Unit **prev;
    struct Unit *u;
    struct Hunk *h;
    struct Section *sec;
    int i;

    prev = &ctx->units;
    u = ctx->units;
    while (u) {
        if (!u->select) {
            *prev = u->next;
            for (i = 0; i < u->num_hunks; i++) {
                h = u->hunk_ptr[i];
                sec = h->hunk_section;
                if (sec->hunk_head == h) {
                    sec->hunk_head = h->next;
                    if (sec->hunk_tail == h)
                        sec->hunk_tail = (struct Hunk *)0;
                } else {
                    struct Hunk *t = sec->hunk_head;
                    while (t && t->next != h)
                        t = t->next;
                    if (t) {
                        t->next = h->next;
                        if (sec->hunk_tail == h)
                            sec->hunk_tail = t;
                    }
                }
                sec->sec_size -= h->data_size;
            }
            u = u->next;
            continue;
        }
        prev = &u->next;
        u = u->next;
    }
}

static void remove_section_from_list(struct Section **head, struct Section *sec)
{
    struct Section **p;

    p = head;
    while (*p) {
        if (*p == sec) {
            *p = sec->next;
            return;
        }
        p = &(*p)->next;
    }
}

struct Section *create_section(struct LinkerContext *ctx, unsigned long type, const char *name)
{
    return create_section_overlay(ctx, type, name, -1);
}

void prepare_overlay_stubs(struct LinkerContext *ctx)
{
    struct XREF *xref;
    struct XDEF *xdef;
    struct Section *sec;
    struct Section *tail;
    struct Hunk *hunk;
    int n_refs;
    int caller_node;
    int target_node;
    int idx;
    unsigned long stub_size;

    ctx->overlay_stub_sec = (struct Section *)0;
    if (!ctx->overlay_mode || !ctx->overlay_nodes || ctx->n_overlay_nodes <= 0)
        return;
    n_refs = 0;
    xref = ctx->xref_list;
    while (xref) {
        xdef = xref->xref_xdef;
        if (xdef && xdef->xdef_unit && xdef->xdef_unit->overlay_node >= 0) {
            target_node = xdef->xdef_unit->overlay_node;
            caller_node = (xref->xref_hunk && xref->xref_hunk->unit_struct)
                ? xref->xref_hunk->unit_struct->overlay_node : -1;
            if (caller_node < 0 ||
                (ctx->overlay_nodes[target_node].parent_index == caller_node))
                n_refs++;
        }
        xref = xref->next;
    }
    if (n_refs <= 0)
        return;
    idx = 0;
    xref = ctx->xref_list;
    while (xref) {
        xdef = xref->xref_xdef;
        if (xdef && xdef->xdef_unit && xdef->xdef_unit->overlay_node >= 0) {
            target_node = xdef->xdef_unit->overlay_node;
            caller_node = (xref->xref_hunk && xref->xref_hunk->unit_struct)
                ? xref->xref_hunk->unit_struct->overlay_node : -1;
            if (caller_node < 0 ||
                (ctx->overlay_nodes[target_node].parent_index == caller_node)) {
                xref->overlay_index = idx++;
            }
        }
        xref = xref->next;
    }
    sec = (struct Section *)alink_alloc_clear(ctx, sizeof(struct Section));
    if (!sec)
        return;
    sec->type = HUNK_CODE;
    strncpy(sec->section_name, "overlay_stubs", ALINK_SECNAMESZ - 1);
    sec->section_name[ALINK_SECNAMESZ - 1] = '\0';
    sec->next = (struct Section *)0;
    stub_size = (unsigned long)n_refs * 8;
    hunk = (struct Hunk *)alink_alloc_clear(ctx, sizeof(struct Hunk));
    if (!hunk)
        return;
    hunk->hunk_data = (unsigned char *)alink_alloc_clear(ctx, stub_size);
    if (!hunk->hunk_data)
        return;
    hunk->data_size = stub_size;
    hunk->hunk_section = sec;
    sec->hunk_head = sec->hunk_tail = hunk;
    sec->sec_size = stub_size;
    tail = ctx->code_sections;
    if (tail) {
        while (tail->next)
            tail = tail->next;
        tail->next = sec;
    } else {
        ctx->code_sections = sec;
    }
    ctx->overlay_stub_sec = sec;
}

/* Cross-section RELOC16/8: collect refs, create one stub hunk per code section that has refs. */
void prepare_jump_stubs(struct LinkerContext *ctx)
{
    struct Unit *u;
    struct Hunk *h;
    struct Section *sec;
    struct JumpStubRef *jr;
    unsigned char *rp;
    unsigned long count;
    unsigned long hunk_num;
    unsigned long off;
    unsigned long stub_size;
    int i;
    int n_refs;

    ctx->jump_stub_refs = (struct JumpStubRef *)0;
    ctx->jump_stub_refs_tail = (struct JumpStubRef *)0;
    u = ctx->units;
    while (u) {
        for (i = 0; i < u->num_hunks; i++) {
            h = u->hunk_ptr[i];
            if (h->hunk_reloc16) {
                rp = h->hunk_reloc16;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    rp += 4;
                    while (count--) {
                        off = read_be32(rp);
                        rp += 4;
                        if (u->hunk_sec[hunk_num] != h->hunk_section) {
                            jr = (struct JumpStubRef *)alink_alloc(ctx, sizeof(struct JumpStubRef));
                            if (!jr)
                                return;
                            jr->next = (struct JumpStubRef *)0;
                            jr->ref_hunk = h;
                            jr->ref_off = off;
                            jr->target_hunk_num = (int)hunk_num;
                            jr->is_reloc16 = 1;
                            jr->stub_hunk = (struct Hunk *)0;
                            jr->stub_off = 0;
                            if (ctx->jump_stub_refs_tail)
                                ctx->jump_stub_refs_tail->next = jr;
                            else
                                ctx->jump_stub_refs = jr;
                            ctx->jump_stub_refs_tail = jr;
                        }
                    }
                }
            }
            if (h->hunk_reloc8) {
                rp = h->hunk_reloc8;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    rp += 4;
                    while (count--) {
                        off = read_be32(rp);
                        rp += 4;
                        if (u->hunk_sec[hunk_num] != h->hunk_section) {
                            jr = (struct JumpStubRef *)alink_alloc(ctx, sizeof(struct JumpStubRef));
                            if (!jr)
                                return;
                            jr->next = (struct JumpStubRef *)0;
                            jr->ref_hunk = h;
                            jr->ref_off = off;
                            jr->target_hunk_num = (int)hunk_num;
                            jr->is_reloc16 = 0;
                            jr->stub_hunk = (struct Hunk *)0;
                            jr->stub_off = 0;
                            if (ctx->jump_stub_refs_tail)
                                ctx->jump_stub_refs_tail->next = jr;
                            else
                                ctx->jump_stub_refs = jr;
                            ctx->jump_stub_refs_tail = jr;
                        }
                    }
                }
            }
        }
        u = u->next;
    }
    if (!ctx->jump_stub_refs)
        return;
    /* One stub hunk per code section that has cross-section refs; append to that section. */
    sec = ctx->code_sections;
    while (sec) {
        n_refs = 0;
        jr = ctx->jump_stub_refs;
        while (jr) {
            if (jr->ref_hunk->hunk_section == sec)
                n_refs++;
            jr = jr->next;
        }
        if (n_refs > 0) {
            stub_size = (unsigned long)n_refs * 6;
            h = (struct Hunk *)alink_alloc_clear(ctx, sizeof(struct Hunk));
            if (!h)
                return;
            h->hunk_data = (unsigned char *)alink_alloc_clear(ctx, stub_size);
            if (!h->hunk_data)
                return;
            h->data_size = stub_size;
            h->hunk_section = sec;
            h->unit_struct = (struct Unit *)0;
            if (sec->hunk_tail) {
                sec->hunk_tail->next = h;
                sec->hunk_tail = h;
            } else {
                sec->hunk_head = sec->hunk_tail = h;
            }
            sec->sec_size += stub_size;
            n_refs = 0;
            jr = ctx->jump_stub_refs;
            while (jr) {
                if (jr->ref_hunk->hunk_section == sec) {
                    jr->stub_hunk = h;
                    jr->stub_off = (unsigned long)n_refs * 6;
                    n_refs++;
                }
                jr = jr->next;
            }
        }
        sec = sec->next;
    }
    /* Overlay code sections: same treatment. */
    if (ctx->overlay_mode && ctx->overlay_nodes) {
        for (i = 0; i < ctx->n_overlay_nodes; i++) {
            sec = ctx->overlay_nodes[i].code_sections;
            while (sec) {
                n_refs = 0;
                jr = ctx->jump_stub_refs;
                while (jr) {
                    if (jr->ref_hunk->hunk_section == sec)
                        n_refs++;
                    jr = jr->next;
                }
                if (n_refs > 0) {
                    stub_size = (unsigned long)n_refs * 6;
                    h = (struct Hunk *)alink_alloc_clear(ctx, sizeof(struct Hunk));
                    if (!h)
                        return;
                    h->hunk_data = (unsigned char *)alink_alloc_clear(ctx, stub_size);
                    if (!h->hunk_data)
                        return;
                    h->data_size = stub_size;
                    h->hunk_section = sec;
                    h->unit_struct = (struct Unit *)0;
                    if (sec->hunk_tail) {
                        sec->hunk_tail->next = h;
                        sec->hunk_tail = h;
                    } else {
                        sec->hunk_head = sec->hunk_tail = h;
                    }
                    sec->sec_size += stub_size;
                    n_refs = 0;
                    jr = ctx->jump_stub_refs;
                    while (jr) {
                        if (jr->ref_hunk->hunk_section == sec) {
                            jr->stub_hunk = h;
                            jr->stub_off = (unsigned long)n_refs * 6;
                            n_refs++;
                        }
                        jr = jr->next;
                    }
                }
                sec = sec->next;
            }
        }
    }
}

struct Section *create_section_overlay(struct LinkerContext *ctx, unsigned long type, const char *name, int node_index)
{
    struct Section **head;
    struct Section *sec;

    if (node_index >= 0 && ctx->overlay_nodes) {
        if (type == HUNK_CODE)
            head = &ctx->overlay_nodes[node_index].code_sections;
        else if (type == HUNK_DATA)
            head = &ctx->overlay_nodes[node_index].data_sections;
        else
            head = &ctx->overlay_nodes[node_index].bss_sections;
    } else {
        if (type == HUNK_CODE)
            head = &ctx->code_sections;
        else if (type == HUNK_DATA)
            head = &ctx->data_sections;
        else
            head = &ctx->bss_sections;
    }
    sec = (struct Section *)alink_alloc_clear(ctx, sizeof(struct Section));
    if (!sec)
        return (struct Section *)0;
    sec->type = type;
    sec->section_id = (unsigned long)ctx->id_cnt++;
    if (name)
        strncpy(sec->section_name, name, ALINK_SECNAMESZ - 1);
    sec->section_name[ALINK_SECNAMESZ - 1] = '\0';
    /*
     * Append: sections keep first-seen order so the startup object's code
     * (the first FROM file) stays hunk 0, where AmigaDOS starts the program.
     */
    sec->next = (struct Section *)0;
    while (*head)
        head = &(*head)->next;
    *head = sec;
    return sec;
}

/* Is xdef one of the definitions in h's HUNK_EXT block? */
static int xdef_in_hunk_ext(struct Hunk *h, struct XDEF *xdef)
{
    unsigned char *p;
    unsigned long v, n, num;

    p = h->hunk_extern;
    for (;;) {
        if (p == xdef->xdef_ptr)
            return 1;
        v = read_be32(p);
        n = v & 0x00FFFFFFUL;
        if (n == 0)
            return 0;
        p += 4 + n * 4;
        if (!(v & 0x80000000UL)) {
            p += 4;                     /* definition value */
        } else {
            if ((v >> 24) == (unsigned long)EXT_COMMON)
                p += 4;                 /* common size */
            num = read_be32(p);
            p += 4 + num * 4;
        }
    }
}

static void resync_hunk_sections(struct LinkerContext *ctx);

void combine_bss_onto_data(struct LinkerContext *ctx)
{
    struct Section *data_sec;
    struct Section *bss_sec;
    struct Hunk *h;
    unsigned long data_only;

    if (ctx->frag_opt || (!ctx->small_data && !ctx->res_opt))
        return;
    data_sec = ctx->data_sections;
    if (!data_sec)
        return;
    while (data_sec->next)
        data_sec = data_sec->next;
    data_only = data_sec->sec_size;
    ctx->data_bas_sec = data_sec;
    bss_sec = ctx->bss_sections;
    while (bss_sec) {
        for (h = bss_sec->hunk_head; h; h = h->next) {
            if (data_sec->hunk_tail) {
                data_sec->hunk_tail->next = h;
                data_sec->hunk_tail = h;
            } else {
                data_sec->hunk_head = data_sec->hunk_tail = h;
            }
            h->hunk_section = data_sec;
            data_sec->sec_size += h->data_size;
        }
        bss_sec->hunk_head = bss_sec->hunk_tail = (struct Hunk *)0;
        bss_sec->sec_size = 0;
        bss_sec = bss_sec->next;
    }
    ctx->bss_sections = (struct Section *)0;
    ctx->data_len_lw = data_only / 4;
    ctx->bss_len_lw = (data_sec->sec_size - data_only) / 4;
    resync_hunk_sections(ctx);
}

/*
 * After hunks move to another section: units' hunk_sec[] and XDEFs
 * defined in a moved hunk follow the hunk.
 */
static void resync_hunk_sections(struct LinkerContext *ctx)
{
    struct Unit *u;
    struct XDEF *xdef;
    struct Hunk *h;
    unsigned long k;
    int i;

    for (u = ctx->units; u; u = u->next)
        for (i = 0; i < u->num_hunks; i++)
            if (u->hunk_ptr[i] && u->hunk_ptr[i]->hunk_section)
                u->hunk_sec[i] = u->hunk_ptr[i]->hunk_section;
    for (k = 0; k < ctx->hash_tab_size; k++) {
        for (xdef = ctx->xdef_hash_tab[k]; xdef; xdef = xdef->next) {
            u = xdef->xdef_unit;
            if (!u || !xdef->xdef_sec)
                continue;
            for (i = 0; i < u->num_hunks; i++) {
                h = u->hunk_ptr[i];
                if (h && h->hunk_extern && xdef->xdef_ptr >= h->hunk_extern
                    && xdef_in_hunk_ext(h, xdef)) {
                    xdef->xdef_sec = h->hunk_section;
                    break;
                }
            }
        }
    }
}

/*
 * SAS/C near data: DATA and BSS sections named __MERGED are always one
 * hunk, the BSS part after the data (vlink and slink do the same), so
 * every d16(A4) field reaches it from _LinkerDB.  With SMALLDATA all
 * data is one section already.
 */
void merge_near_data(struct LinkerContext *ctx)
{
    struct Section *ds, *bs, **pp;
    struct Hunk *h;
    unsigned long data_only;

    ctx->near_sec = (struct Section *)0;
    ctx->near_bss_off = ctx->near_bss_len = 0;
    if (ctx->data_bas_sec) {
        ctx->near_sec = ctx->data_bas_sec;
        ctx->near_bss_off = ctx->data_len_lw * 4;
        ctx->near_bss_len = ctx->bss_len_lw * 4;
        return;
    }
    for (ds = ctx->data_sections; ds; ds = ds->next)
        if (strcmp(ds->section_name, "__MERGED") == 0)
            break;
    for (bs = ctx->bss_sections; bs; bs = bs->next)
        if (strcmp(bs->section_name, "__MERGED") == 0)
            break;
    if (!ds) {
        if (bs) {
            ctx->near_sec = bs;
            ctx->near_bss_len = bs->sec_size;
        }
        return;
    }
    ctx->near_sec = ds;
    data_only = ds->sec_size;
    ctx->near_bss_off = data_only;
    if (!bs)
        return;
    for (h = bs->hunk_head; h; h = h->next) {
        h->hunk_section = ds;
        ds->sec_size += h->data_size;
    }
    if (bs->hunk_head) {
        if (ds->hunk_tail)
            ds->hunk_tail->next = bs->hunk_head;
        else
            ds->hunk_head = bs->hunk_head;
        ds->hunk_tail = bs->hunk_tail;
    }
    ctx->near_bss_len = ds->sec_size - data_only;
    for (pp = &ctx->bss_sections; *pp; pp = &(*pp)->next)
        if (*pp == bs) {
            *pp = bs->next;
            break;
        }
    resync_hunk_sections(ctx);
}


void set_section_ids(struct LinkerContext *ctx)
{
    struct Section *sec;
    unsigned long id;
    int i;

    id = 0;
    sec = ctx->code_sections;
    while (sec) {
        sec->section_id = id++;
        sec = sec->next;
    }
    sec = ctx->data_sections;
    while (sec) {
        sec->section_id = id++;
        sec = sec->next;
    }
    sec = ctx->bss_sections;
    while (sec) {
        sec->section_id = id++;
        sec = sec->next;
    }
    if (ctx->overlay_mode && ctx->overlay_nodes) {
        for (i = 0; i < ctx->n_overlay_nodes; i++) {
            sec = ctx->overlay_nodes[i].code_sections;
            while (sec) {
                sec->section_id = id++;
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].data_sections;
            while (sec) {
                sec->section_id = id++;
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].bss_sections;
            while (sec) {
                sec->section_id = id++;
                sec = sec->next;
            }
        }
    }
}

void kill_zero_sections(struct LinkerContext *ctx)
{
    struct Section **head;
    struct Section *sec;
    struct Section *next;
    int i;

    if (!ctx->rem_empty)
        return;
    head = &ctx->code_sections;
    sec = *head;
    while (sec) {
        next = sec->next;
        if (sec->sec_size == 0)
            remove_section_from_list(head, sec);
        sec = next;
    }
    head = &ctx->data_sections;
    sec = *head;
    while (sec) {
        next = sec->next;
        if (sec->sec_size == 0)
            remove_section_from_list(head, sec);
        sec = next;
    }
    head = &ctx->bss_sections;
    sec = *head;
    while (sec) {
        next = sec->next;
        if (sec->sec_size == 0)
            remove_section_from_list(head, sec);
        sec = next;
    }
    if (ctx->overlay_mode && ctx->overlay_nodes) {
        for (i = 0; i < ctx->n_overlay_nodes; i++) {
            head = &ctx->overlay_nodes[i].code_sections;
            sec = *head;
            while (sec) {
                next = sec->next;
                if (sec->sec_size == 0)
                    remove_section_from_list(head, sec);
                sec = next;
            }
            head = &ctx->overlay_nodes[i].data_sections;
            sec = *head;
            while (sec) {
                next = sec->next;
                if (sec->sec_size == 0)
                    remove_section_from_list(head, sec);
                sec = next;
            }
            head = &ctx->overlay_nodes[i].bss_sections;
            sec = *head;
            while (sec) {
                next = sec->next;
                if (sec->sec_size == 0)
                    remove_section_from_list(head, sec);
                sec = next;
            }
        }
    }
}

void calc_hunk_offsets(struct LinkerContext *ctx)
{
    struct Unit *u;
    struct Hunk *h;
    struct Section *sec;
    unsigned long offset;
    unsigned long root_hunks;
    unsigned long run;
    int i;

    for (sec = ctx->code_sections; sec; sec = sec->next) {
        offset = 0;
        for (h = sec->hunk_head; h; h = h->next) {
            h->sec_base_offset = offset;
            offset += h->data_size;
        }
    }
    for (sec = ctx->data_sections; sec; sec = sec->next) {
        offset = 0;
        for (h = sec->hunk_head; h; h = h->next) {
            h->sec_base_offset = offset;
            offset += h->data_size;
        }
    }
    for (sec = ctx->bss_sections; sec; sec = sec->next) {
        offset = 0;
        for (h = sec->hunk_head; h; h = h->next) {
            h->sec_base_offset = offset;
            offset += h->data_size;
        }
    }
    if (ctx->overlay_mode && ctx->overlay_nodes) {
        for (i = 0; i < ctx->n_overlay_nodes; i++) {
            sec = ctx->overlay_nodes[i].code_sections;
            while (sec) {
                offset = 0;
                for (h = sec->hunk_head; h; h = h->next) {
                    h->sec_base_offset = offset;
                    offset += h->data_size;
                }
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].data_sections;
            while (sec) {
                offset = 0;
                for (h = sec->hunk_head; h; h = h->next) {
                    h->sec_base_offset = offset;
                    offset += h->data_size;
                }
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].bss_sections;
            while (sec) {
                offset = 0;
                for (h = sec->hunk_head; h; h = h->next) {
                    h->sec_base_offset = offset;
                    offset += h->data_size;
                }
                sec = sec->next;
            }
        }
        root_hunks = 0;
        sec = ctx->code_sections;
        while (sec) {
            for (h = sec->hunk_head; h; h = h->next)
                root_hunks++;
            sec = sec->next;
        }
        sec = ctx->data_sections;
        while (sec) {
            for (h = sec->hunk_head; h; h = h->next)
                root_hunks++;
            sec = sec->next;
        }
        sec = ctx->bss_sections;
        while (sec) {
            for (h = sec->hunk_head; h; h = h->next)
                root_hunks++;
            sec = sec->next;
        }
        run = root_hunks;
        for (i = 0; i < ctx->n_overlay_nodes; i++) {
            ctx->overlay_nodes[i].first_hunk = run;
            ctx->overlay_nodes[i].num_hunks = 0;
            sec = ctx->overlay_nodes[i].code_sections;
            while (sec) {
                for (h = sec->hunk_head; h; h = h->next)
                    ctx->overlay_nodes[i].num_hunks++;
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].data_sections;
            while (sec) {
                for (h = sec->hunk_head; h; h = h->next)
                    ctx->overlay_nodes[i].num_hunks++;
                sec = sec->next;
            }
            sec = ctx->overlay_nodes[i].bss_sections;
            while (sec) {
                for (h = sec->hunk_head; h; h = h->next)
                    ctx->overlay_nodes[i].num_hunks++;
                sec = sec->next;
            }
            run += ctx->overlay_nodes[i].num_hunks;
        }
        ctx->overlay_table_size = run;
    }
    u = ctx->units;
    while (u) {
        for (i = 0; i < u->num_hunks; i++)
            u->hunk_offset[i] = u->hunk_ptr[i]->sec_base_offset;
        u = u->next;
    }
}

/* Offset in its section of the hunk whose HUNK_EXT holds xdef; -1 if none. */
static long xdef_hunk_base(struct XDEF *xdef)
{
    struct Unit *u;
    struct Hunk *h;
    unsigned char *p;
    unsigned long v, n, num;
    int i;

    u = xdef->xdef_unit;
    if (!u)
        return -1L;
    for (i = 0; i < u->num_hunks; i++) {
        h = u->hunk_ptr[i];
        if (!h || !h->hunk_extern || h->hunk_section != xdef->xdef_sec)
            continue;
        p = h->hunk_extern;
        for (;;) {
            if (p == xdef->xdef_ptr)
                return (long)h->sec_base_offset;
            v = read_be32(p);
            n = v & 0x00FFFFFFUL;
            if (n == 0)
                break;
            p += 4 + n * 4;
            if (!(v & 0x80000000UL)) {
                p += 4;                     /* definition value */
            } else {
                if ((v >> 24) == (unsigned long)EXT_COMMON)
                    p += 4;                 /* common size */
                num = read_be32(p);
                p += 4 + num * 4;
            }
        }
    }
    return -1L;
}

struct Ref16Stub *find_ref16_stub(struct LinkerContext *ctx, struct Hunk *h, struct XDEF *xdef)
{
    struct Ref16Stub *s;

    for (s = ctx->ref16_stubs; s; s = s->next)
        if (s->ref_hunk == h && s->xdef == xdef && xdef)
            return s;
    return (struct Ref16Stub *)0;
}

struct Ref16Stub *find_reloc16_stub(struct LinkerContext *ctx, struct Hunk *h, struct Hunk *th, long toff)
{
    struct Ref16Stub *s;

    for (s = ctx->ref16_stubs; s; s = s->next)
        if (s->ref_hunk == h && !s->xdef && s->tgt_hunk == th && s->tgt_off == toff)
            return s;
    return (struct Ref16Stub *)0;
}

/*
 * Only a branch can go through a JMP.L stub: bra.w/bsr.w/Bcc.w, or
 * jmp/jsr d16(PC), whose extension word is the field at off.
 */
int ref16_is_branch(struct Hunk *h, unsigned long off)
{
    unsigned int op;

    if (!h->hunk_data || off < 2 || off + 2 > h->data_size)
        return 0;
    op = ((unsigned int)h->hunk_data[off - 2] << 8) | h->hunk_data[off - 1];
    return (op & 0xF0FFU) == 0x6000U || op == 0x4EBAU || op == 0x4EFAU;
}

/* a new 6-byte slot in the stub hunk that follows h */
static struct Ref16Stub *new_ref16_stub(struct LinkerContext *ctx, struct Hunk *h)
{
    struct Hunk *sh;
    struct Ref16Stub *st, *sc;
    unsigned long nsz;

    sh = h->next;
    if (!sh || sh->unit_struct || sh->hunk_extern != (unsigned char *)h) {
        sh = (struct Hunk *)alink_alloc_clear(ctx, sizeof(struct Hunk));
        if (!sh)
            return (struct Ref16Stub *)0;
        sh->hunk_section = h->hunk_section;
        sh->unit_struct = (struct Unit *)0;
        /* marks the owner; cleared before output */
        sh->hunk_extern = (unsigned char *)h;
        sh->next = h->next;
        h->next = sh;
        if (h->hunk_section->hunk_tail == h)
            h->hunk_section->hunk_tail = sh;
    }
    st = (struct Ref16Stub *)alink_alloc_clear(ctx, sizeof(struct Ref16Stub));
    if (!st)
        return (struct Ref16Stub *)0;
    st->ref_hunk = h;
    st->stub_hunk = sh;
    /* 6-byte stubs; the hunk stays a whole number of longwords */
    st->stub_off = 0;
    for (sc = ctx->ref16_stubs; sc; sc = sc->next)
        if (sc->stub_hunk == sh)
            st->stub_off += 6;
    st->next = ctx->ref16_stubs;
    ctx->ref16_stubs = st;
    nsz = (st->stub_off + 6 + 3) & ~3UL;
    h->hunk_section->sec_size += nsz - sh->data_size;
    sh->data_size = nsz;
    return st;
}

/*
 * ALVs: give each EXT_REF16 branch that cannot reach its target a JMP.L
 * stub right after the calling hunk (a hunk's own code is under 32K, so
 * the stub is in reach), and the same for a RELOC16 branch within one
 * section (an object over 32K).  Stubs move later hunks, so repeat
 * until no new one is needed.  Call after calc_hunk_offsets; recomputes
 * offsets.
 */
void prepare_ref16_stubs(struct LinkerContext *ctx)
{
    struct XREF *xref;
    struct XDEF *xdef;
    struct Unit *u;
    struct Hunk *h, *th, *sh;
    struct Ref16Stub *st;
    unsigned char *p, *rp;
    unsigned long nl, num, k, count, hunk_num, off;
    long base, target, field, disp, toff;
    int added, rounds, i;

    ctx->ref16_stubs = (struct Ref16Stub *)0;
    if (ctx->overlay_mode)
        return;
    for (rounds = 0; rounds < 32; rounds++) {
        added = 0;
        for (xref = ctx->xref_list; xref; xref = xref->next) {
            xdef = xref->xref_xdef;
            h = xref->xref_hunk;
            if (xref->xref_type != EXT_REF16 || !xdef || !h || !h->hunk_data
                || xref->overlay_index >= 0 || !xdef->xdef_sec
                || xdef_type(xdef) == EXT_ABS)
                continue;
            if (find_ref16_stub(ctx, h, xdef))
                continue;
            base = xdef_hunk_base(xdef);
            if (base < 0)
                continue;       /* left to correction's checks */
            target = base + (long)xdef_value(xdef);
            p = xref->xref_ptr;
            nl = read_be32(p) & 0x00FFFFFFUL;
            p += 4 + nl * 4;
            num = read_be32(p);
            p += 4;
            for (k = 0; k < num; k++) {
                off = read_be32(p + k * 4);
                field = (long)h->sec_base_offset + (long)off;
                disp = target - field;
                if ((xdef->xdef_sec != h->hunk_section
                        || disp < -32768L || disp > 32767L)
                    && ref16_is_branch(h, off))
                    break;
            }
            if (k == num)
                continue;       /* every call reaches (or cannot use a stub) */
            st = new_ref16_stub(ctx, h);
            if (!st)
                return;
            st->xdef = xdef;
            added = 1;
        }
        /* RELOC16 branches inside one section that went out of reach */
        for (u = ctx->units; u; u = u->next) {
            for (i = 0; i < u->num_hunks; i++) {
                h = u->hunk_ptr[i];
                if (!h || !h->hunk_reloc16 || !h->hunk_data)
                    continue;
                rp = h->hunk_reloc16;
                for (;;) {
                    count = read_be32(rp);
                    rp += 4;
                    if (count == 0)
                        break;
                    hunk_num = read_be32(rp);
                    rp += 4;
                    th = u->hunk_ptr[hunk_num];
                    for (; count; count--, rp += 4) {
                        off = read_be32(rp);
                        if (!th || u->hunk_sec[hunk_num] != h->hunk_section
                            || !ref16_is_branch(h, off))
                            continue;
                        toff = (short)((h->hunk_data[off] << 8) | h->hunk_data[off + 1]);
                        disp = (long)th->sec_base_offset + toff
                            - (long)h->sec_base_offset - (long)off;
                        if (disp >= -32768L && disp <= 32767L)
                            continue;
                        if (find_reloc16_stub(ctx, h, th, toff))
                            continue;
                        st = new_ref16_stub(ctx, h);
                        if (!st)
                            return;
                        st->tgt_hunk = th;
                        st->tgt_off = toff;
                        added = 1;
                    }
                }
            }
        }
        if (!added)
            break;
        calc_hunk_offsets(ctx);
    }
    /* stub hunks: data and a clean HUNK_EXT pointer */
    for (st = ctx->ref16_stubs; st; st = st->next) {
        sh = st->stub_hunk;
        if (sh->hunk_extern) {
            sh->hunk_extern = (unsigned char *)0;
            sh->hunk_data = (unsigned char *)alink_alloc_clear(ctx, sh->data_size);
        }
    }
}
