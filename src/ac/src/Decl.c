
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
 * $Log:	Decl.c,v $
 * Revision 3.33  90/04/04  23:17:41  lionel
 * Fixed parsing of multidimensional arrays.
 * 
 * Revision 3.32  90/02/03  16:23:20  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Decl.c
 * 
 * Manages typedef's and variable declarations in the symbol table.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

TYP            *head = NULL;
TYP            *tail = NULL;
char           *declid = NULL;
TABLE           tagtable = {NULL, NULL};
/*
 * Block scope for tags: inside a { } block, tag_block is set and
 * tag_mark is the tag table's tail when the block began (NULL if it was
 * empty).  Tags after it were declared in the block; compound() drops
 * them at its end.
 */
int             tag_block = 0;
SYM            *tag_mark = NULL;

TYP             stdconst = {bt_long, 1, 0, 4, {NULL, NULL}, 0, "const", QUAL_CONST};

/* Bitfield packing state while declare() runs for struct/union members. */
static int      bf_bits_used = -1;
static int      bf_unit_bytes = 0;

/*
 * Pending SAS/C __asm on the current declarator.  Applied to the next
 * bt_func created in decl2(), and/or to head when seen as a specifier.
 */
static int      decl_asm_pending = 0;

/*
 * SAS/C __regargs / __stdargs / __saveds / __interrupt / __asm.  decl() collects
 * specifier keywords in decl_cc_spec; declare() copies them into
 * decl_cc_pending per declarator, and decl2() moves them onto the first
 * bt_func built.  Never OR them into head: head may be a typedef's shared
 * TYP, and the return type is not the function.
 */
static int      decl_cc_spec = 0;

/*
 * Declaration specifiers come in any order (C89 3.5).  dodecl() keeps the
 * qualifiers it reads ahead of a storage class (const static int x) in
 * decl_pre_qual; decl() leaves a storage class that follows the type
 * (int static x) in decl_late_class, or 0.
 */
static int      decl_pre_qual = 0;
static int      decl_late_class = 0;
static int      decl_cc_pending = 0;

extern int      lc_complit;
extern void     defer_flush();
extern void     fdefer_flush();     /* Init.c: frame bytes used by compound literals */
void    decl2(), declenum(), enumbody(), declstruct();
static SYM     *tent_previous();
static void     tent_note(), tent_defined(), tent_flush();
extern void     doinit_bss();       /* Init.c */
extern void     near_label();       /* OutCode.c: -data=near */
extern int      near_far_type();
extern TYP     *expression();    /* Expr.c: typeof (expr) */
void    decl1(void);
void    decl_callconv(void);
void    parse_alignas(void);
void    apply_decl_alignas(TYP *tp);

/*
 * Map __d0..__d7 / __a0..__a6 to ASMREG_* codes (0 if not a reg keyword).
 */
static int
m68k_reg_to_asmreg(st)
    int             st;
{
    if (st >= kw_d0 && st <= kw_d7)
        return ASMREG_D0 + (st - kw_d0);
    if (st >= kw_a0 && st <= kw_a6)
        return ASMREG_A0 + (st - kw_a0);
    return ASMREG_NONE;
}

/*
 * Consume optional SAS/C register keyword (from __REG__(d0, ...)).
 * Accept both keyword tokens (__d0 from SearchKW) and plain ids named
 * "__d0".."__a6" so a partial self-host rebuild still parses NDK headers.
 */
/*
 * Register named by the last register __d0.. keyword, for declproto() to
 * record against the parameter it is building (SAS/C __asm functions).
 */
static int      decl_pending_asmreg = ASMREG_NONE;

extern void     asmreg_note();      /* RegArgs.c */

static void
accept_m68k_regkw()
{
    char           *s;
    int             r;

    r = m68k_reg_to_asmreg(lastst);
    if (r != ASMREG_NONE) {
        decl_pending_asmreg = r;
        getsym();
        return;
    }
    if (lastst != id)
        return;
    s = lastid;
    if (s[0] != '_' || s[1] != '_' || s[2] == '\0' || s[3] == '\0'
        || s[4] != '\0')
        return;
    if (s[2] == 'd' && s[3] >= '0' && s[3] <= '7') {
        decl_pending_asmreg = ASMREG_D0 + (s[3] - '0');
        getsym();
    }
    else if (s[2] == 'a' && s[3] >= '0' && s[3] <= '6') {
        decl_pending_asmreg = ASMREG_A0 + (s[3] - '0');
        getsym();
    }
}

void    apply_qualifiers();

/* Pending _Alignas/alignas value for the current declaration (0 = none). */
static int      decl_alignas = 0;

/*
 * Enum parameters must be declared as int.  Callers push 4-byte ints
 * (default promotions / pea).  A callee that uses enum e_sc / enum e_bt
 * (2-byte) shifts later args by -2: declare() then read ilc from 14(A5)
 * instead of 16(A5), so ICON16L(ilc) was always 0 and every struct member
 * was emitted as (A0) instead of N(A0).  Gen-2 overwrote SYM.next and
 * flooded the console with gigabytes of output.
 */
int     declare(TABLE *table, int al, int ilc, int ztype, int ral);
void    structbody(TYP *tp, int ztype);
void    dodecl(int defclass);

extern SYM      *search();
extern long     intexpr();
extern int      fatal;
extern int      castbegin();
extern void     needpunc();

#ifdef  GENERATE_DBX
extern int      dbx_ident();
#endif

extern struct snode *asmstmt();
extern char    *xalloc();

static int
typesize_mul(count, elemsize)
    int count, elemsize;
{
    /*
     * Incomplete types have tp->size == -1 while a tag is being defined.
     * Skip the scale when the element size is not yet known.
     *
     * Product via u16_product() - never calls ac.lib .lmuls at runtime.
     * Unpoison (e_sc<<16)|n via ICON16L.  Do NOT invent elemsize==4 when
     * the low half is 0: that turned unsigned char chstack[20] into
     * DS.b 80 under ac-self (self/GetSym.s).  Callers must pass
     * type_size(head), not a raw poisoned head->size.
     *
     * When elemsize collapses to 0 after unpoison, returning bare `count`
     * made int *a[10] / int a[10] emit DS.b 10.  Prefer 4-byte elements
     * (pointer/int width) over count-only BSS.
     */
    if (elemsize == -1)
        return count;
    /*
     * icon_unpoison, not ICON16L: 34000 (large frames) is not
     * (e_sc<<16)|n.  ICON16L(34000) is -31536 and type_size then
     * returned 0, so char buf[34000] got no frame and smashed A5.
     */
    /*
     * Whole 32-bit product: icon_unpoison and u16_product took
     * char b[70000] / long a[36000] modulo 64K (DS.b 4464 / 12928).
     */
    if (elemsize <= 0)
        elemsize = 4;
    if (count <= 0)
        return 0;
    return (int) safe_lmul((long) count, (long) elemsize);
}

int
type_size(tp)
    TYP            *tp;
{
    long            sz;
    int             t;
    int             esz;
    int             n;

    /*
     * Arrays are bt_pointer nodes with val_flag set; only real pointers
     * are always four bytes on the 680x0.
     *
     * Never trust a raw tp->size through ICON16L alone: SAS/C/ac-self can
     * leave (e_sc<<16) in the high word.  ICON16L(393216)==0, which made
     * every struct member offset 0, emptied BSS, and produced ac-self2
     * RELOC32 to hunk 2099356 ("not executable").
     */
    if (tp == NULL)
        return 0;

    t = (int) tp->type;
    /* Real pointers only - sized arrays keep val_flag != 0 (see declare()). */
    if (t == bt_pointer && tp->val_flag == 0)
        return 4;

    switch (t) {
    case bt_char:
    case bt_uchar:
    case bt_bool:
        return 1;
    case bt_short:
    case bt_ushort:
        return 2;
    case bt_enum:
        return 4;   /* SAS F.3.9: enumeration type is int */
    case bt_long:
    case bt_unsigned:
    case bt_ulong:
    case bt_float:
        return 4;
    case bt_longlong:
    case bt_ulonglong:
    case bt_double:
        return 8;
    case bt_func:
    case bt_ifunc:
    case bt_void:
        return 0;
    default:
        break;
    }

    /*
     * Sized array: tp->size should be count*elemsize.  When typesize_mul
     * (or an older compiler) left a bare count (e.g. 10 for int *[10]),
     * recompute from the element type - modulo mismatch is the signal.
     */
    if (t == bt_pointer && tp->val_flag != 0 && tp->btp != NULL) {
        esz = type_size(tp->btp);
        if (esz <= 0)
            esz = 4;
        sz = (long) tp->size;   /* not icon_unpoison: 64K..16M are real */
        if (sz > 0L && esz > 0) {
            if (sz < (long) esz || (sz % (long) esz) != 0L) {
                n = (int) sz;
                if (n > 0 && n < 65536)
                    return (int) u16_product((long) n, (long) esz);
            }
            return (int) sz;
        }
        if (sz <= 0L)
            return 0;
        return (int) sz;
    }

    sz = icon_unpoison((long) tp->size);
    if (sz <= 0)
        return 0;
    return (int) sz;
}

int
imax(int i, int j)
{
    return (i > j) ? i : j;
}

char           *
litlate(char *s)
{
    char           *p;

    p = (char *) xalloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}

SYM            *
copysym(SYM *sp)
{
    SYM            *esp;
    int             siz;

    siz = SZ_SYM;
    ++global_flag;
    esp = (SYM *) xalloc(siz);
    --global_flag;

    if (esp != NULL) {
        *esp = *sp;
        esp->next = NULL;
    }
    return (esp);
}


TYP            *
maketype(enum e_bt bt, int siz)
{
    TYP            *tp;

    tp = (TYP *) xalloc(SZ_TYP);
    tp->val_flag = 0;
    tp->_pad_typ = 0;
    tp->size = siz;
    tp->type = bt;
    tp->sname = NULL;
    tp->lst.head = NULL;
    tp->lst.tail = NULL;
    tp->btp = NULL;
    tp->qualifiers = 0;  /* Initialize qualifiers to none */
    tp->mem_section = 0; /* Initialize memory section to none */
    tp->kr_func = 0;
    tp->cplx = 0;
    return tp;
}

/*
 * Shallow copy.  Parameter "array of T" -> "pointer to T" must not
 * clear val_flag on a shared typedef (Str_30 in dhry.h): later locals
 * of that type became uninitialized pointers and strcpy wrote to junk.
 */
TYP *
copy_type(tp)
    TYP            *tp;
{
    TYP            *np;

    if (tp == NULL)
        return NULL;
    np = (TYP *) xalloc(SZ_TYP);
    memcpy((char *) np, (char *) tp, SZ_TYP);
    return np;
}

/*
 * const/volatile on the declaration's base type.  A typedef name gives
 * head as the typedef's own type: qualify a copy, or "volatile ULONG x"
 * in one struct made every ULONG in the file volatile (and const).  A
 * struct or union stays shared - a copy would miss the members of one
 * completed later - so "volatile struct S" still marks S everywhere.
 */
/*
 * C99 _Complex: the declaration's float or double base type becomes the
 * complex type, laid out as struct { T re; T im; } (cplx 1 float, 2
 * double; long double is double).  Expressions on it are calls of the
 * crt/ac_complex.c helpers (Expr.c); values are returned in registers.
 */
TYP            *
complex_type(kind)
    int             kind;
{
    TYP            *tp, *bt;
    SYM            *re, *im;
    int             n;

    n = (kind == 1) ? 4 : 8;
    bt = maketype(kind == 1 ? bt_float : bt_double, n);
    tp = maketype(bt_struct, 2 * n);
    tp->val_flag = 1;
    tp->cplx = (char) kind;
    tp->sname = (kind == 1) ? "float _Complex" : "double _Complex";
    re = (SYM *) xalloc(SZ_SYM);
    im = (SYM *) xalloc(SZ_SYM);
    re->name = "__re";
    re->storage_class = sc_member;
    re->storage_type = sc_member;
    re->value.i = 0;
    re->tp = bt;
    re->next = im;
    im->name = "__im";
    im->storage_class = sc_member;
    im->storage_type = sc_member;
    im->value.i = n;
    im->tp = bt;
    im->next = NULL;
    tp->lst.head = re;
    tp->lst.tail = im;
    return tp;
}

void
complex_head()
{
    int             q;

    if (head == NULL || (head->type != bt_float && head->type != bt_double)) {
        error(ERR_SYNTAX, "_Complex needs float, double or long double");
        return;
    }
    q = head->qualifiers;
    head = complex_type(head->type == bt_float ? 1 : 2);
    head->qualifiers = (char) q;
    tail = head;
}

static void
qualify_head(q)
    int             q;
{
    TYP            *np;

    if (head == NULL || (head->qualifiers & q) == q)
        return;
    if (head->type != bt_struct && head->type != bt_union) {
        np = copy_type(head);
        if (tail == head)
            tail = np;
        head = np;
    }
    head->qualifiers |= (char) q;
}

/*
 * __chip / __far / __near / __fast on the declaration's base type: mark a
 * copy, as qualify_head does, or "UWORD __chip a[]" made every later
 * UWORD variable chip data (and "struct Image __chip i" every Image).  A
 * struct or union is copied only once complete (size known): members
 * added later would be missed by a copy.
 */
static void
mem_head(m)
    int             m;
{
    TYP            *np;

    if (head == NULL || head->mem_section == m)
        return;
    if ((head->type != bt_struct && head->type != bt_union) || head->size > 0) {
        np = copy_type(head);
        if (tail == head)
            tail = np;
        head = np;
    }
    head->mem_section = (char) m;
}

TYP            *
istypedef(TABLE *table)
{
    SYM            *sp;

    if (lastst == id) {
        if (table != NULL && table != &lsyms && table != &gsyms) {
            sp = search(lastid, table->head);
            if (sp != NULL && sp->tp != NULL && sp->tp->type == bt_typedef)
                return (sp->tp->btp);
        }
        /*
         * The innermost declaration of the name decides (C89 3.1.2.1):
         * a block-scope variable or parameter named like a file-scope
         * typedef hides it, e.g. "struct IntuiMessage *Msg;" under the
         * NDK's "typedef ... *Msg".
         */
        sp = search(lastid, lsyms.head);
        if (sp != NULL)
            return ((sp->tp != NULL && sp->tp->type == bt_typedef)
                    ? sp->tp->btp : NULL);
        sp = search(lastid, gsyms.head);
        if (sp != NULL && sp->tp != NULL && sp->tp->type == bt_typedef)
            return (sp->tp->btp);
    }
    return (NULL);
}

int
is_class_error(void)
{
    if (lastst == kw_auto) {
        error( ERR_SYNTAX, "auto keyword in wrong position" );
        getsym();
    }
    else if (lastst == kw_register) {
        error( ERR_SYNTAX, "register keyword in wrong position" );
        getsym();
    }
    return (0);
}

/*
 * Collect C integer type-specifier lists in any order (C89/C99/C23):
 * signed/unsigned, short, long/long long, int, char; also long double.
 * Sets head/tail.  Returns 1 on success, 0 if no specifiers were seen.
 */
static int
decl_int_specs()
{
    int             sign;       /* 0 none, 1 signed, 2 unsigned */
    int             nshort;
    int             nlong;
    int             saw_char;
    int             saw_int;
    int             cont;
    int             bad;
    int             quals;      /* qualifiers among the specifiers */

    sign = 0;
    nshort = 0;
    nlong = 0;
    saw_char = 0;
    saw_int = 0;
    cont = 1;
    bad = 0;
    quals = 0;

    while (cont) {
        switch (lastst) {
        case kw_signed:
            if (sign)
                bad = 1;
            else
                sign = 1;
            getsym();
            break;
        case kw_unsigned:
            if (sign)
                bad = 1;
            else
                sign = 2;
            getsym();
            break;
        case kw_short:
            if (nshort || nlong)
                bad = 1;
            else
                nshort = 1;
            getsym();
            break;
        case kw_long:
            if (nshort || nlong >= 2)
                bad = 1;
            else
                nlong++;
            getsym();
            break;
        case kw_int:
            if (saw_int || saw_char)
                bad = 1;
            else
                saw_int = 1;
            getsym();
            break;
        case kw_char:
            if (saw_char || saw_int || nshort || nlong)
                bad = 1;
            else
                saw_char = 1;
            getsym();
            break;
        case kw_const:          /* unsigned const char (C89 3.5.3) */
            quals |= QUAL_CONST;
            getsym();
            break;
        case kw_volatile:
            quals |= QUAL_VOLATILE;
            getsym();
            break;
        case kw_double:
            /* long double - map to double (8 bytes) on Amiga */
            if (nlong == 1 && !nshort && !saw_char && !saw_int && sign == 0) {
                head = tail = maketype(bt_double, 8);
                head->qualifiers |= quals;
                getsym();
                return 1;
            }
            cont = 0;
            break;
        default:
            cont = 0;
            break;
        }
    }

    if (bad)
        error(ERR_SYNTAX, "invalid type specifier combination");

    if (!(sign || nshort || nlong || saw_char || saw_int))
        return 0;

    if (saw_char) {
        if (sign == 2)
            head = tail = maketype(bt_uchar, 1);
        else
            head = tail = maketype(bt_char, 1);
    } else if (nshort) {
        if (sign == 2)
            head = tail = maketype(bt_ushort, 2);
        else
            head = tail = maketype(bt_short, 2);
    } else if (nlong >= 2) {
        if (sign == 2)
            head = tail = maketype(bt_ulonglong, 8);
        else
            head = tail = maketype(bt_longlong, 8);
    } else if (nlong == 1) {
        if (sign == 2)
            head = tail = maketype(bt_unsigned, 4);
        else
            head = tail = maketype(bt_long, 4);
    } else {
        /* int / signed / unsigned [int] */
        if (sign == 2)
            head = tail = maketype(bt_unsigned, 4);
        else
            head = tail = maketype(bt_long, 4);
    }
    head->qualifiers |= quals;
    return 1;
}

void
decl(TABLE *table)
{
    TYP            *tp;

    switch (lastst) {
    case kw_typedef:
        getsym();
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- SHOULD NEVER HAPPEN\n" );
#endif
        break;
    case kw_auto:
        getsym();
        decl(table);
        break;
    case kw_register:
        getsym();
        /* SAS/C: register __d0 LONG x  (from __REG__(d0, LONG x)) */
        accept_m68k_regkw();
        decl(table);
        break;
    case kw_asm:
        /*
         * SAS/C __asm (compiler-specific.h __ASM__): registerized
         * parameter convention.  May appear as a declaration specifier.
         */
        getsym();
        decl_cc_spec |= QUAL_ASM;
        decl(table);
        break;
    case kw_aligned:
        /* SAS/C __aligned: force 4-byte alignment (like alignas(4)). */
        getsym();
        if (decl_alignas < 4)
            decl_alignas = 4;
        decl(table);
        apply_decl_alignas(head);
        break;
    case kw_const:
        getsym();
        decl(table);
        qualify_head(QUAL_CONST);
        break;
    case kw_volatile:
        getsym();
        decl(table);
        qualify_head(QUAL_VOLATILE);
        break;
    case kw_complex:
        /* _Complex double, _Complex float, _Complex long double */
        getsym();
        decl(table);
        complex_head();
        break;
    case kw_restrict:
    case kw_inline:
    case kw_noreturn:
        /* Accepted as no-ops; no codegen effect yet. */
        getsym();
        decl(table);
        break;
    case kw_alignas:
        /* C11/C23: alignas(N) / alignas(type) as a declaration specifier. */
        parse_alignas();
        decl(table);
        apply_decl_alignas(head);
        break;
    case kw_chip:
        getsym();
        decl(table);
        mem_head(MEM_CHIP);
        break;
    case kw_far:
        getsym();
        decl(table);
        mem_head(MEM_FAR);
        break;
    case kw_near:
        getsym();
        decl(table);
        mem_head(MEM_NEAR);
        break;
    case kw_fast:
        getsym();
        decl(table);
        mem_head(MEM_FAST);
        break;
    case kw_interrupt:
        getsym();
        decl_cc_spec |= QUAL_INTERRUPT;
        decl(table);
        break;
    case kw_regargs:
        getsym();
        decl_cc_spec |= QUAL_REGARGS;
        decl(table);
        break;
    case kw_stdargs:
        getsym();
        decl_cc_spec |= QUAL_STDARGS;
        decl(table);
        break;
    case kw_saveds:
        getsym();
        decl_cc_spec |= QUAL_SAVEDS;
        decl(table);
        break;
    case kw_char:
        head = tail = maketype(bt_char, 1);
        getsym();
        is_class_error();
        break;
    case kw_short:
    case kw_long:
    case kw_int:
    case kw_signed:
    case kw_unsigned:
        /* Any-order C type-specifier lists (unsigned long int, long unsigned, ...) */
        if (!decl_int_specs())
            head = tail = maketype(bt_long, 4);
        is_class_error();
        break;
    case kw_void:
        /* Historically treated as 4-byte int for void * / void returns */
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_bool:
        head = tail = maketype(bt_bool, 1);
        getsym();
        is_class_error();
        break;
    /* Exact-width names map onto the same base types as char/short/long/ll */
    case kw_int8:
        head = tail = maketype(bt_char, 1);
        getsym();
        is_class_error();
        break;
    case kw_uint8:
        head = tail = maketype(bt_uchar, 1);
        getsym();
        is_class_error();
        break;
    case kw_int16:
        head = tail = maketype(bt_short, 2);
        getsym();
        is_class_error();
        break;
    case kw_uint16:
        head = tail = maketype(bt_ushort, 2);
        getsym();
        is_class_error();
        break;
    case kw_int32:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_uint32:
        head = tail = maketype(bt_unsigned, 4);
        getsym();
        is_class_error();
        break;
    case kw_int64:
        head = tail = maketype(bt_longlong, 8);
        getsym();
        is_class_error();
        break;
    case kw_uint64:
        head = tail = maketype(bt_ulonglong, 8);
        getsym();
        is_class_error();
        break;
    case kw_intptr:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_uintptr:
        head = tail = maketype(bt_unsigned, 4);
        getsym();
        is_class_error();
        break;
    case kw_intmax:
        head = tail = maketype(bt_longlong, 8);
        getsym();
        is_class_error();
        break;
    case kw_uintmax:
        head = tail = maketype(bt_ulonglong, 8);
        getsym();
        is_class_error();
        break;
    /* POSIX names from <sys/types.h>; cclib typedefs them to these widths. */
    case kw_off_t:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_ssize_t:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_mode_t:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_time_t:
        head = tail = maketype(bt_long, 4);
        getsym();
        is_class_error();
        break;
    case kw_size_t:
        head = tail = maketype(bt_unsigned, 4);
        getsym();
        is_class_error();
        break;
    case kw_typeof:
        /*
         * C23 typeof ( expression | type-name ), GCC __typeof__: the type,
         * as if from a typedef.  The expression is parsed for its type
         * only, never evaluated (as for sizeof).  typeof_unqual drops
         * const/volatile/restrict.
         */
        {
            int             unqual;
            TYP            *save_head, *save_tail, *ttp;
            char           *save_declid;
            struct enode   *ep;

            /* typeof_unqual / __typeof_unqual__: the name ends "unqual" */
            {
                int             n;

                n = (int) strlen(lastid);
                unqual = n >= 6
                    && strcmp(lastid + n - 6, "unqual") == 0;
                if (!unqual && n >= 8)
                    unqual = strcmp(lastid + n - 8, "unqual__") == 0;
            }
            getsym();
            needpunc(openpa);
            ttp = NULL;
            if (castbegin(lastst)) {
                save_head = head;
                save_tail = tail;
                save_declid = declid;
                head = tail = NULL;
                declid = NULL;
                decl(NULL);
                decl1();
                ttp = head;
                head = save_head;
                tail = save_tail;
                declid = save_declid;
            }
            else
                ttp = expression(&ep);
            needpunc(closepa);
            if (ttp == NULL) {
                error(ERR_IDEXPECT, "typeof needs an expression or a type");
                ttp = maketype(bt_long, 4);
            }
            if (unqual && ttp->qualifiers != 0) {
                ttp = copy_type(ttp);
                ttp->qualifiers = 0;
            }
            head = tail = ttp;
        }
        break;
    case id:        /* no type declarator, or could be a typedef  */
        if ((tp = istypedef(table)) != NULL) {
            head = tail = tp;
            getsym();
        }
        else
            head = tail = maketype(bt_long, 4);
        break;
    case kw_float:
        head = tail = maketype(bt_float, 4);
        getsym();
        is_class_error();
        break;
    case kw_double:
        head = tail = maketype(bt_double, 8);
        getsym();
        is_class_error();
        break;
    case kw_enum:
        getsym();
        declenum(table);
        is_class_error();
        break;
    case kw_struct:
        getsym();
        declstruct(bt_struct);
        is_class_error();
        break;
    case kw_union:
        getsym();
        declstruct(bt_union);
        is_class_error();
        break;
    }
    /*
     * C89 3.5.3: qualifiers may follow the type specifier, as in
     * "char const *p" or "S volatile v".  Same effect as leading ones.
     */
    while (lastst == kw_const || lastst == kw_volatile
           || lastst == kw_restrict || lastst == kw_complex
           || lastst == kw_inline || lastst == kw_noreturn
           || lastst == kw_static || lastst == kw_extern) {
        if (lastst == kw_static || lastst == kw_extern)
            decl_late_class = lastst;
        else if (lastst == kw_const)
            qualify_head(QUAL_CONST);
        else if (lastst == kw_volatile)
            qualify_head(QUAL_VOLATILE);
        else if (lastst == kw_complex) {
            /* double _Complex, float _Complex, long double _Complex */
            getsym();
            complex_head();
            continue;
        }
        getsym();
    }
}

/*
 * SAS/C allows calling-convention keywords between the base type and the
 * declarator:  void __stdargs (*f)(long);  void __saveds foo(void);
 * Also __asm from compiler-specific.h __ASM__.
 */
void
decl_callconv(void)
{
    while (lastst == kw_stdargs || lastst == kw_regargs
           || lastst == kw_saveds || lastst == kw_interrupt
           || lastst == kw_asm) {
        if (lastst == kw_asm)
            decl_cc_pending |= QUAL_ASM;
        else if (lastst == kw_stdargs)
            decl_cc_pending |= QUAL_STDARGS;
        else if (lastst == kw_regargs)
            decl_cc_pending |= QUAL_REGARGS;
        else if (lastst == kw_saveds)
            decl_cc_pending |= QUAL_SAVEDS;
        else if (lastst == kw_interrupt)
            decl_cc_pending |= QUAL_INTERRUPT;
        getsym();
    }
    /*
     * SAS/C memory keywords may also follow the type, as in
     * "int __chip buf[64];" or "int __far func(void);" - same effect as
     * leading them (see decl(): kw_chip / kw_far / kw_near / kw_fast).
     */
    while (lastst == kw_chip || lastst == kw_far || lastst == kw_near
           || lastst == kw_fast) {
        mem_head((lastst == kw_chip) ? MEM_CHIP
                 : (lastst == kw_far) ? MEM_FAR
                 : (lastst == kw_near) ? MEM_NEAR : MEM_FAST);
        getsym();
    }
    /* alignas may appear after the type: int alignas(8) x; */
    while (lastst == kw_alignas) {
        parse_alignas();
        apply_decl_alignas(head);
    }
}

/*
 * Parse _Alignas(const-expr) / alignas(type-name).  Updates decl_alignas
 * to the maximum requested alignment (powers of two; 0 is ignored).
 */
void
parse_alignas(void)
{
    long            val;
    int             a;
    TYP            *save_head;
    TYP            *save_tail;
    char           *save_declid;

    getsym();
    needpunc(openpa);
    if (castbegin(lastst)) {
        save_head = head;
        save_tail = tail;
        save_declid = declid;
        head = tail = NULL;
        declid = NULL;
        decl(NULL);
        decl1();
        if (head != NULL)
            a = alignment(head);
        else
            a = 0;
        head = save_head;
        tail = save_tail;
        declid = save_declid;
    } else {
        val = intexpr();
        a = (int) val;
    }
    needpunc(closepa);
    if (a < 0)
        a = 0;
    /* alignas(0) is a no-op; otherwise require a power of two. */
    if (a != 0 && (a & (a - 1)) != 0) {
        error(ERR_SYNTAX, "alignas requires a power-of-two alignment");
        a = 0;
    }
    if (a > 8) {
        /* Amiga CNOP supports 2/4/8; larger requests are capped. */
        warning(ERR_SYNTAX, "alignas capped at 8 for m68k");
        a = 8;
    }
    if (a > decl_alignas)
        decl_alignas = a;
}

void
apply_decl_alignas(tp)
    TYP            *tp;
{
    if (tp == NULL || decl_alignas <= 0)
        return;
    if ((unsigned char) tp->_pad_typ < (unsigned) decl_alignas)
        tp->_pad_typ = (char) decl_alignas;
}

/*
 * A function declarator nested in parentheses, as in T (*f(int x))[4]:
 * decl2() leaves it here and the outermost grouping in decl1() makes it
 * a definition (bt_ifunc, parameters kept) if a body follows.
 */
static int      decl_group_depth = 0;
static TYP     *decl_pend_func = NULL;
static SYM     *decl_pend_h;
static SYM     *decl_pend_t;

void
decl1(void)
{
    TYP            *temp1, *temp2, *temp3, *temp4;

    decl_callconv();

    switch (lastst) {
    case kw_bool:
        /* SAS/C: typedef enum { false, true } bool;  bool is a C23 type
         * keyword; accept it as the declarator name.  Later `bool` still
         * parses as the built-in type (searchkw wins over the typedef).
         */
    case kw_off_t:
    case kw_ssize_t:
    case kw_mode_t:
    case kw_time_t:
    case kw_size_t:
        /* typedef long off_t; in <sys/types.h> -- name is already a type. */
    case id:
        declid = litlate(lastid);
        getsym();
        decl2();
        break;
    case star:
        /*
         * pointer: * type-qualifier-list_opt pointer_opt
         * Qualifiers after * bind to the pointer (int *const p).
         */
        temp1 = maketype(bt_pointer, 4);
        temp1->btp = head;
        head = temp1;
        if (tail == NULL)
            tail = head;
        getsym();
        while (lastst == kw_const || lastst == kw_volatile
               || lastst == kw_restrict || lastst == kw_asm
               || lastst == kw_stdargs || lastst == kw_regargs
               || lastst == kw_saveds || lastst == kw_interrupt) {
            if (lastst == kw_const)
                temp1->qualifiers |= QUAL_CONST;
            else if (lastst == kw_volatile)
                temp1->qualifiers |= QUAL_VOLATILE;
            else if (lastst == kw_asm) {
                /* LONG (* __asm name)(args) - __asm binds to the function. */
                decl_asm_pending = 1;
                temp1->qualifiers |= QUAL_ASM;
            } else if (lastst == kw_stdargs)
                temp1->qualifiers |= QUAL_STDARGS;
            else if (lastst == kw_regargs)
                temp1->qualifiers |= QUAL_REGARGS;
            else if (lastst == kw_saveds)
                temp1->qualifiers |= QUAL_SAVEDS;
            else if (lastst == kw_interrupt)
                temp1->qualifiers |= QUAL_INTERRUPT;
            /* restrict: accepted, no QUAL bit yet */
            getsym();
        }
        decl1();
        break;
    case openpa:
        getsym();
        temp1 = head;
        temp2 = tail;
        head = tail = NULL;
        decl_group_depth++;
        decl1();
        decl_group_depth--;
        needpunc(closepa);
        temp3 = head;
        temp4 = tail;
        head = temp1;
        tail = temp2;
        /*
         * SAS/C: "the indirection operator (*) resets all special
         * keywords".  void __regargs (*f)(int) binds __regargs to the
         * pointer, not the function; void (* __regargs f)(int) is the
         * register-call form (kept on the pointer, see fn_type_regargs).
         */
        if (temp3 != NULL)
            decl_cc_pending = 0;
        decl2();
        if (temp4 != NULL) {
            temp4->btp = head;
            if (temp4->type == bt_pointer && temp4->val_flag != 0
                && head != NULL)
                temp4->size = typesize_mul(temp4->size, type_size(head));
        }
        /* (name) alone, as in T (name)[4]: decl2 built the whole type */
        if (temp3 != NULL)
            head = temp3;
        if (decl_group_depth == 0 && decl_pend_func != NULL) {
            if (lastst == begin)
                decl_pend_func->type = bt_ifunc;
            else {
                lsyms.head = decl_pend_h;
                lsyms.tail = decl_pend_t;
            }
            decl_pend_func = NULL;
        }
        break;
    default:
        decl2();
        break;
    }
}

/*
 * The bound of a parameter's array: int a[n] is only int *a, so a value
 * that is not constant does not matter (0).
 */
static int      decl_in_parm = 0;

static int
parm_bound()
{
    TYP            *tp;
    struct enode   *node;
    long            val;
    extern TYP     *exprnc();
    extern int      icon_const_value();

    if (lastst == star) {               /* int a[*] */
        getsym();
        if (lastst == closebr)
            return 0;
        error(ERR_SYNTAX, NULL);
        return 0;
    }
    tp = exprnc(&node);
    if (tp == NULL) {
        error(ERR_SYNTAX, NULL);
        return 0;
    }
    opt0(&node);
    if (icon_const_value(node, &val))
        return (int) val;
    if (declid == NULL && decl_group_depth > 0)
        error(ERR_SYNTAX, "variable length arrays are not supported");
    return 0;
}

void
decl2(void)
{
    TYP            *temp1;

    switch (lastst) {
    case openbr:
        getsym();
        temp1 = maketype(bt_pointer, 4);
        temp1->val_flag = 1;
        if (lastst == closebr) {
            temp1->size = 0;
            temp1->val_flag = 1;
            getsym();
        }
        else {
            /*
             * The bound may hold a cast: char b[(uint32_t) 32] (Mbed TLS
             * PSA_HASH_LENGTH).  Parsing its type name rewrites the global
             * head/tail, which made the element type uint32_t.
             */
            TYP            *save_head, *save_tail;
            char           *save_declid;

            /* C99: qualifiers and static in a parameter's [] */
            while (lastst == kw_static || lastst == kw_const
                   || lastst == kw_volatile || lastst == kw_restrict)
                getsym();
            save_head = head;
            save_tail = tail;
            save_declid = declid;
            if (lastst == closebr)
                temp1->size = 0;
            else if (decl_in_parm)
                temp1->size = parm_bound();
            else
                temp1->size = intexpr();
            head = save_head;
            tail = save_tail;
            declid = save_declid;
            needpunc(closebr);
        }
        decl2();
        if (head != NULL) {
            /* type_size() ignores poisoned tp->size for builtins. */
            temp1->size = typesize_mul(temp1->size, type_size(head));
        }
        temp1->btp = head;
        head = temp1;
        if (tail == NULL)
            tail = head;
        break;
    case openpa:
        getsym();
        temp1 = maketype(bt_func, 0);
        temp1->val_flag = 1;
        temp1->btp = head;
        if (decl_asm_pending) {
            temp1->qualifiers |= QUAL_ASM;
            decl_asm_pending = 0;
        }
        temp1->qualifiers |= decl_cc_pending;
        decl_cc_pending = 0;
        head = temp1;
        if (lastst == closepa) {
            getsym();
            if (lastst == begin)
                temp1->type = bt_ifunc;
            else if (lastst == closepa && decl_group_depth > 0
                     && decl_pend_func == NULL) {
                decl_pend_func = temp1;     /* see the prototype case */
                decl_pend_h = lsyms.head;
                decl_pend_t = lsyms.tail;
            }
        }
        else if (castbegin(lastst)) {
            /*
             * ANSI prototype parameter list: void (*f)(long), atexit(void (*)(void)),
             * int foo(int);  Parse now so tokens are not left for needpunc(';').
             * declproto() clobbers global head/tail/declid - restore the function
             * type in temp1 afterward so the outer declarator stays consistent.
             */
            {
                SYM            *save_h;
                SYM            *save_t;
                char           *save_declid;
                int             save_cc_spec, save_depth;
                TYP            *save_tail, *save_pend;

                save_h = lsyms.head;
                save_t = lsyms.tail;
                save_tail = tail;
                save_declid = declid;
                save_cc_spec = decl_cc_spec;
                proto_ellipsis = 0;
                /*
                 * A grouping in the list is not one of ours: with
                 * T (*f(int))(int (*)(void)) { ... } the parameter's (*)
                 * settled f as a mere declaration.
                 */
                save_depth = decl_group_depth;
                save_pend = decl_pend_func;
                decl_group_depth = 0;
                decl_pend_func = NULL;
                declproto(&temp1->lst);
                decl_group_depth = save_depth;
                decl_pend_func = save_pend;
                /* Parameter keywords must not leak to the outer declarator. */
                decl_cc_spec = save_cc_spec;
                decl_cc_pending = 0;
                if (proto_ellipsis)
                    temp1->qualifiers |= QUAL_VARIADIC;
                needpunc(closepa);
                head = temp1;
                /*
                 * Keep the outer declarator's tail: in T (*f(int))[4]
                 * the pointer is the tail that the [4] attaches to.
                 */
                tail = save_tail != NULL ? save_tail : temp1;
                declid = save_declid;
                if (lastst == begin)
                    temp1->type = bt_ifunc;
                else if (lastst == closepa && decl_group_depth > 0
                         && decl_pend_func == NULL) {
                    /*
                     * T (*f(int x))[4] { ... }: whether this is a
                     * definition is known only after the enclosing
                     * declarator; decl1() decides and keeps or drops
                     * the parameters.
                     */
                    temp1->type = bt_func;
                    decl_pend_func = temp1;
                    decl_pend_h = save_h;
                    decl_pend_t = save_t;
                }
                else {
                    temp1->type = bt_func;
                    lsyms.head = save_h;
                    lsyms.tail = save_t;
                }
            }
        }
        else {
            /* K&R identifier list - leave tokens for funcbody(). */
            temp1->type = bt_ifunc;
            temp1->kr_func = 1;
        }
        break;
    }
}

/*
 * C89 3.7.1: a parameter declared "function returning T" (int f(int),
 * or a function typedef as Mbed TLS's ssl_tls_prf_t tls_prf) is adjusted
 * to "pointer to function returning T".  Left as a function, calls and
 * uses took the address of its stack slot.
 */
static TYP     *
param_fn_pointer(tp)
    TYP            *tp;
{
    TYP            *p;

    p = maketype(bt_pointer, 4);
    p->btp = tp;
    p->val_flag = 0;
    return p;
}

/*
 * A local that takes its space from the shared area (lc_agg): a struct,
 * union or array of known size.  Those are never register variables, so
 * two of them in sibling blocks may share frame space without changing
 * what the optimizer sees.
 */
static int
auto_shares(tp)
    TYP            *tp;
{
    if (tp == NULL || type_size(tp) <= 0)
        return 0;
    if (tp->type == bt_struct || tp->type == bt_union)
        return 1;
    return tp->type == bt_pointer && tp->val_flag != 0;
}

/* frame bytes of a local array of 2+ bytes (rounded even), else 0 */
static int
auto_array_size(al, tp)
    int             al;
    TYP            *tp;
{
    int             sz;

    if (al != sc_auto || tp == NULL || tp->type != bt_pointer
        || tp->val_flag == 0)
        return 0;
    sz = type_size(tp);
    if (sz < 2)
        return 0;
    return (sz + 1) & ~1;
}

int
alignment(TYP *tp)
{
    int             a;
    int             forced;

    if (tp == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to alignment.\n" );
#endif
        return (AL_CHAR);
    }
    switch (tp->type) {
    case bt_char:
    case bt_uchar:
    case bt_bool:
        a = AL_CHAR;
        break;
    case bt_short:
    case bt_ushort:
        a = AL_SHORT;
        break;
    case bt_long:
    case bt_unsigned:
        a = AL_LONG;
        break;
    case bt_longlong:
    case bt_ulonglong:
        a = AL_LONG;  /* 8-byte objects still 2-byte-aligned on 68000 */
        break;
    case bt_enum:
        a = AL_LONG;  /* enum is int-sized; even alignment like long */
        break;
    case bt_pointer:
        if (tp->val_flag)
            a = alignment(tp->btp);
        else
            a = AL_POINTER;
        break;
    case bt_float:
        a = AL_FLOAT;
        break;
    case bt_double:
        a = AL_DOUBLE;
        break;
    case bt_struct:
    case bt_union:
        a = AL_STRUCT;
        break;
    default:
        a = AL_CHAR;
        break;
    }
    /* _Alignas / alignas stored in _pad_typ (0 = none). */
    forced = (unsigned char) tp->_pad_typ;
    if (forced > a)
        a = forced;
    return a;
}

int
declare(table, al, ilc, ztype, ral)
    TABLE          *table;
    int             al;     /* enum e_sc - must be int (see prototype) */
    int             ilc;
    int             ztype;  /* enum e_bt */
    int             ral;    /* enum e_sc */

/*
 * process declarations of the form:
 * 
 * <type>  <decl>, <decl>...;
 * 
 * leaves the declarations in the symbol table pointed to by table and returns
 * the number of bytes declared. al is the allocation type to assign, ilc is
 * the initial location counter. if al is sc_member then no initialization
 * will be processed. ztype should be bt_struct for normal and in structure
 * declarations and sc_union for in union declarations.
 * 
 * If al == sc_auto && ral == sc_member then we are processing parameters
 * 
 */
{
    SYM            *sp, *sp1;
    TYP            *dhead, *tp2;
    int             nbytes = 0, num, agg = 0;
    int             save_cc_spec, cc_spec, pre_qual;

    pre_qual = decl_pre_qual;
    decl_pre_qual = 0;
    /* Local copy: nested declare() (struct members) must not clobber it. */
    save_cc_spec = decl_cc_spec;
    decl_cc_spec = 0;
    if (lastst == kw_typedef) {
        getsym();
        decl(table);
        if (pre_qual != 0)
            qualify_head(pre_qual);
        cc_spec = decl_cc_spec;
        decl_cc_spec = save_cc_spec;
        dhead = head;
        apply_decl_alignas(dhead);
        for (;;) {
            declid = NULL;
            decl_cc_pending = cc_spec;
            decl1();
            if (declid != NULL) {
                sp = (SYM *) xalloc(SZ_SYM);
                sp->name = declid;
                sp->storage_class = sc_type;
                sp->value.i = 0;
                tp2 = maketype(bt_typedef, 0);
                tp2->btp = head;
                tp2->size = head->size;
                head = tp2;
                sp->tp = head;
                insert(sp, table);
#ifdef  GENERATE_DBX
                dbx_ident(sp);
#endif
            }
            if (lastst != comma)
                break;
            needpunc(comma);
            head = dhead;
        }
        needpunc(semicolon);
        decl_alignas = 0;
        return (0);
    }

    decl_late_class = 0;
    decl(table);
    if (pre_qual != 0)
        qualify_head(pre_qual);
    if (decl_late_class != 0 && al != sc_member && ral != sc_member) {
        if (decl_late_class == kw_static)
            al = sc_static;
        else {
            al = sc_external;
            table = &gsyms;
        }
        ilc = 0;
    }
    decl_late_class = 0;
    cc_spec = decl_cc_spec;
    decl_cc_spec = save_cc_spec;
    dhead = head;
    apply_decl_alignas(dhead);
    for (;;) {
        declid = NULL;
        decl_asm_pending = 0;
        decl_cc_pending = cc_spec;
        decl1();

        if (head == NULL) {
            error( ERR_SYNTAX, "unknown type" );
            break;
        }
        
        if (ral == sc_member && al == sc_auto || ral == sc_parameter) {
            ral = sc_parameter; /* Parameter Decl */
            /*
             * Keep char/short/enum as declared so &param and sizeof work.
             * Float is still widened to double to match parmlist (en_cfd pushes
             * 8 bytes).  Func.c places char at +3 and short at +2 in a
             * 4-byte big-endian slot.
             */
            if (head->type == bt_float) {
                head = tail = maketype(bt_double, 8);
                head->kr_func = 1;      /* declared float: Func.c */
            }
            /*
             * C89: a parameter declared as "array of T" is adjusted to
             * "pointer to T".  Only apply here (parameters), never to
             * globals like char *incldir[10] (array of pointers).
             */
            if (head->type == bt_pointer && head->val_flag != 0) {
                head = tail = copy_type(head);
                head->val_flag = 0;
                head->size = 4;
            }
            /* ... and "function returning T" to "pointer to function" */
            else if (head->type == bt_func || head->type == bt_ifunc)
                head = param_fn_pointer(head);
        }

        /*
         * C11 anonymous struct or union: a member with the name "",
         * whose members member_find() (Expr.c) looks through.
         */
        if (declid == NULL && al == sc_member && lastst == semicolon
            && (head->type == bt_struct || head->type == bt_union)
            && head->sname == NULL && head->size > 0)
            declid = "";

        if (declid != NULL || (al == sc_member && lastst == colon)) {
            /*
             * C89 bitfields: type declarator_opt : width ;
             * Pack consecutive fields into storage units of the base type.
             */
            if (al == sc_member && lastst == colon) {
                int             width;
                int             unit_bytes;
                int             unit_bits;
                int             byte_off;

                getsym();
                width = (int) intexpr();
                if (width < 0 || width > 32) {
                    error(ERR_SYNTAX, "invalid bitfield width");
                    width = 1;
                }
                unit_bytes = type_size(head);
                if (unit_bytes <= 0)
                    unit_bytes = 4;
                if (unit_bytes > 4)
                    unit_bytes = 4;
                unit_bits = unit_bytes * 8;

                if (width == 0) {
                    /* Zero-width: align to next unit boundary. */
                    bf_bits_used = unit_bits;
                } else {
                    int             bitpos, acc_off;

                    if (bf_bits_used < 0 || bf_unit_bytes != unit_bytes
                        || bf_bits_used + width > unit_bits) {
                        num = alignment(head);
                        if (num <= 0)
                            num = 1;
                        if (ztype != bt_union) {
                            while (safe_lmod(ilc + nbytes, num) != 0)
                                ++nbytes;
                            byte_off = ilc + nbytes;
                            nbytes += unit_bytes;
                        } else {
                            byte_off = ilc;
                            if (unit_bytes > nbytes)
                                nbytes = unit_bytes;
                        }
                        bf_bits_used = 0;
                        bf_unit_bytes = unit_bytes;
                    } else {
                        if (ztype == bt_union)
                            byte_off = ilc;
                        else
                            byte_off = ilc + nbytes - unit_bytes;
                    }

                    /*
                     * SAS/C F.3.9: allocate bitfields left-to-right in the
                     * storage unit (MSB first on big-endian m68k).  bitpos
                     * is the right-shift count to bring the field to bit 0.
                     */
                    bitpos = unit_bits - bf_bits_used - width;
                    if (bitpos < 0)
                        bitpos = 0;
                    /*
                     * Fields are read and written as a long: a char or
                     * short unit is the top of the long that starts at
                     * it, or at the even address before it.
                     */
                    acc_off = byte_off;
                    if (unit_bytes < 4) {
                        bitpos += 32 - unit_bits;
                        if (byte_off & 1) {
                            acc_off--;
                            bitpos -= 8;
                        }
                    }

                    if (declid != NULL) {
                        sp = (SYM *) xalloc(SZ_SYM);
                        sp->name = declid;
                        sp->storage_class = al;
                        sp->storage_type = ral;
                        sp->next = NULL;
                        sp->tp = head;
                        sp->value.i = SYM_BF_ENC(acc_off, bitpos, width);
                        insert(sp, table);
#ifdef  GENERATE_DBX
                        dbx_ident(sp);
#endif
                    }
                    bf_bits_used += width;
                }

                if (lastst == semicolon)
                    break;
                needpunc(comma);
                if (!declbegin(table, lastst))
                    break;
                head = dhead;
                continue;
            }

            /* Non-bitfield member ends the current bitfield unit. */
            if (al == sc_member) {
                bf_bits_used = -1;
                bf_unit_bytes = 0;
            }

            if (declid == NULL)
                goto decl_list_tail;

            sp = (SYM *) xalloc(SZ_SYM);
            sp->name = declid;
            sp->storage_class = al;
            sp->storage_type = ral;
            sp->next = NULL;
            sp->value.i = 0;
            num = alignment(head);
            if (num <= 0)
                num = 1;
            /*
             * Local arrays start even, as globals do (CNOP 0,2): an auto's
             * address is -(ilc + nbytes + size), so the size is rounded up
             * too.  Word/long moves on them are then safe on the 68000
             * (memcpy builtins, string initializers).
             */
            if (auto_array_size(al, head) > 0 && num < 2)
                num = 2;
            /*
             * Only bump nbytes here so lc_static stays accurate.
             * CNOP must be emitted in doinit() in the object's real
             * section (BSS vs DATA).  A DATA-section CNOP left BSS
             * odd; ac-self then skipped the pad when lc tracking
             * drifted, and A68k rejected move.l to odd _optarg.
             */
            /* stay below compound literals already placed in the frame */
            agg = al == sc_auto && ral != sc_member && ral != sc_parameter
                && !Options.Debug && auto_shares(head);
            if (al == sc_auto && ral != sc_member && ral != sc_parameter
                && !agg && ilc + nbytes < lc_complit)
                nbytes = lc_complit - ilc;
            if (safe_lmod(ilc + nbytes, num) != 0) {
                while (safe_lmod(ilc + nbytes, num) != 0)
                    ++nbytes;
            }
            sp->tp = head;
            if (al == sc_static) {
                sp->value.i = nextlabel++;
                /* -data=near: its storage goes in __MERGED (Init.c) */
                if (OPT_REF(OPT_OFF_DataNear) && head != NULL
                    && head->type != bt_func && head->type != bt_ifunc
                    && !near_far_type(head))
                    near_label((long) sp->value.i);
                if (sp->tp->type == bt_ifunc) {
                    sp1 = search(sp->name, table->head);
                    if (sp1 != NULL && sp1->tp->type == bt_func) {
                        sp->value.i = sp1->value.i;
                    }
                }
            }
            else if (ztype == bt_union)
                sp->value.i = (long) ilc;
            else if (al != sc_auto)
                sp->value.i = (long) ilc + (long) nbytes;
            else if (agg) {
                /* shared area: provisional offset, see AC_AGG_BIAS */
                int asz = auto_array_size(al, head) > 0
                    ? auto_array_size(al, head) : type_size(head);

                lc_agg = (lc_agg + 3) & ~3;
                sp->value.i = -AC_AGG_BIAS - (long) lc_agg - (long) asz;
                lc_agg += (asz + 3) & ~3;
                if (lc_agg > lc_agg_max)
                    lc_agg_max = lc_agg;
            }
            else
                /* Full 32-bit frame offset; ICON16L truncated past +/-32K. */
                sp->value.i = -(long) ilc - (long) nbytes
                    - (long) (auto_array_size(al, head) > 0
                              ? auto_array_size(al, head) : type_size(head));

            if (sp->tp->type == bt_func) {
                if (sp->storage_class == sc_global || 
                    sp->storage_class == sc_auto) {
                    sp->storage_class = sc_external;
                }
            }

            if (ztype == bt_union) {
                {
                    int tsz;

                    tsz = type_size(sp->tp);
                    if (tsz > 0)
                        nbytes = imax(nbytes, tsz);
                }
            }
            else if (al != sc_external && !agg) {
                int tsz;

                tsz = type_size(head);
                if (auto_array_size(al, head) > 0)
                    tsz = auto_array_size(al, head);
                if (tsz > 0)
                    nbytes += tsz;
            }

            /*
             * C tentative definitions: `int x; int x = 5;`, or
             * `APTR FuncTab[];` then `APTR FuncTab[] = {...};` at file
             * scope, are one object.  Reuse the first symbol (one label,
             * one XDEF, the same static label) and take the completed
             * type; tent_* defers the BSS until the end of the file.
             */
            sp1 = NULL;
            if (table == &gsyms && (al == sc_global || al == sc_static)
                && sp->tp->type != bt_func && sp->tp->type != bt_ifunc)
                sp1 = tent_previous(sp);
            if (sp1 != NULL) {
                if (type_size(sp->tp) > 0 || lastst == assign)
                    sp1->tp = sp->tp;
                sp = sp1;
            }
            else if (sp->tp->type != bt_ifunc) 
                insert(sp, table);
            else {
                sp1 = search(sp->name, table->head);
                if (sp1 == NULL || sp1->tp->type != bt_func) 
                    insert(sp, table);
                else {
#if 0
                    if ((sp1->storage_class != sp->storage_class) ||
                        (sp1->storage_type  != sp->storage_type ))
                        error( ERR_SYNTAX, "storage class is not consistant" );
#endif
                    sp1->tp = sp->tp;
                    sp1->storage_class = sp->storage_class;
                    sp1->storage_type  = sp->storage_type;
                    sp1->value.i = sp->value.i;
                    sp = sp1;
                }
            }

            /* an unsized char a[] = "..." gets its size here */
            if (al == sc_auto) {
                /* a compound literal in the initializer goes past sp */
                if (ral != sc_member && ral != sc_parameter
                    && ilc + nbytes > lc_complit)
                    lc_complit = ilc + nbytes;
                nbytes += doinitauto(sp);
            }

            if ((al == sc_global || al == sc_static) &&
                (sp->tp->type != bt_func && sp->tp->type != bt_ifunc)) {
                if (table == &gsyms && lastst != assign)
                    tent_note(sp);      /* BSS at the end, unless defined */
                else {
                    if (table == &gsyms)
                        tent_defined(sp);
                    doinit(sp);
                }
            }

#ifdef  GENERATE_DBX
            if (ral != sc_parameter)
                dbx_ident(sp);
#endif

            if (sp->tp->type == bt_ifunc) { /* function body follows */
                funcbody(sp);
                decl_alignas = 0;
                return nbytes;
            }
        }

    decl_list_tail:
        if (lastst == semicolon)
            break;

        needpunc(comma);

        if (!declbegin(table, lastst))
            break;
        head = dhead;
    }
    getsym();
    decl_alignas = 0;
    return nbytes;
}

int
declbegin(table, st)
    TABLE          *table;
    int             st; /* enum e_sym -- int width for ac-self params */
{
    /*
     * Called only after the comma of a declarator list, where C always
     * expects a declarator: a name that is a typedef in an outer scope
     * is the new identifier ("double CurrSeg[3], Point[3];").
     */
    table = table;
    return st == star || st == id || st == openpa || st == openbr;
}

/*
 * True if lastst begins a block-level declaration (C99 mixed decls).
 * Matches the tokens dodecl(sc_auto) will accept before falling through
 * to a statement.
 */
int
blockdeclbegin()
{
    switch (lastst) {
    case kw_static_assert:
    case kw_alignas:
    case kw_typedef:
    case kw_static:
    case kw_extern:
    case kw_auto:
    case kw_register:
    case asmconst:
        return 1;
    default:
        return castbegin(lastst);
    }
}

/*
 * C99 for-init declaration: only auto/register objects (plus type
 * specifiers / castbegin).  No typedef/static/extern/static_assert.
 */
int
fordeclbegin()
{
    if (lastst == kw_auto || lastst == kw_register || lastst == kw_alignas)
        return 1;
    if (lastst == kw_typedef || lastst == kw_static || lastst == kw_extern
        || lastst == kw_static_assert || lastst == asmconst)
        return 0;
    return castbegin(lastst);
}

void
declenum(TABLE *table)
{
    SYM            *sp;

    ++global_flag;

    if (lastst == id) {
        if ((sp = search(lastid, tagtable.head)) == NULL) {
            sp = (SYM *) xalloc(SZ_SYM);
            memset( (char *)sp, 0, SZ_SYM);
            sp->storage_class = sc_type;
            sp->name = litlate(lastid);
            sp->tp = (TYP *) xalloc(SZ_TYP);
            sp->tp->type = bt_enum;
            sp->tp->size = 4;   /* SAS F.3.9: enumeration values are int */
            sp->tp->lst.head = NULL;
            sp->tp->lst.tail = NULL;
            sp->tp->btp = NULL;
            sp->tp->sname = sp->name;
            getsym();
            insert(sp, &tagtable);  /* GNU C: "enum E;" may come first */
            if (lastst == begin) {
                getsym();
                enumbody(sp, table);
#ifdef  GENERATE_DBX
                dbx_ident(sp);
#endif
            }
        }
        else {
            getsym();
            if (lastst == begin) {
                getsym();
                enumbody(sp, table);
            }
        }
        head = sp->tp;
    }
    else {
        sp = (SYM *) xalloc(SZ_SYM);
        memset( (char *)sp, 0, SZ_SYM );
        sp->storage_class = sc_type;
        sp->name = NULL;
        sp->tp = (TYP *) xalloc(SZ_TYP);
        sp->tp->type = bt_enum;
        sp->tp->size = 4;   /* anonymous enum also int-sized */
        sp->tp->lst.head = NULL;
        sp->tp->lst.tail = NULL;
        sp->tp->btp = NULL;
        sp->tp->sname = NULL;
        if (lastst != begin)
            error(ERR_INCOMPLETE, NULL);
        else {
            getsym();
            enumbody(sp, table);
#ifdef  GENERATE_DBX
            dbx_ident(sp);
#endif
        }
        head = sp->tp;
    }

    --global_flag;
}

void
enumbody(SYM *sym_sp, TABLE *table)
{
    int             evalue;
    SYM            *sp, *sp2;
    extern int      in_function;

    /* constants named in a struct or a cast belong to the scope around it */
    if (table != &gsyms && table != &lsyms)
        table = in_function ? &lsyms : &gsyms;
    evalue = 0;
    /*
     * SAS/C compiler.h: typedef enum { false, true } bool;
     * true/false are C23 keywords; lastid still holds the spelling.
     */
    while (lastst == id || lastst == kw_true || lastst == kw_false) {
        sp = (SYM *) xalloc(SZ_SYM);
        sp->name = litlate(lastid);
        sp->storage_class = sc_const;
        sp->value.i = evalue++;
        sp->tp = &stdconst;
        insert(sp, table);
        sp2 = copysym(sp);
        insert(sp2, &(sym_sp->tp->lst));
        getsym();   /* Skip the identifier */
        if (lastst == assign) {
            getsym();
            sp->value.i = sp2->value.i = intexpr();
            evalue = (sp->value.i) + 1;
        }
        if (lastst == comma)
            getsym();
        else if (lastst != end)
            break;
    }
    needpunc(end);
}

/* TRUE if tag sp was declared in the current scope */
static int
tag_is_local(sp)
    SYM            *sp;
{
    SYM            *p;

    if (!tag_block)
        return TRUE;
    for (p = tag_mark ? tag_mark->next : tagtable.head; p != NULL; p = p->next)
        if (p == sp)
            return TRUE;
    return FALSE;
}

/* a new tag sp of type ztype, entered in the current scope, its body next */
static SYM     *
new_tag_def(name, ztype)
    char           *name;
    enum e_bt       ztype;
{
    SYM            *sp;

    sp = (SYM *) xalloc(SZ_SYM);
    memset((char *)sp, 0, SZ_SYM);
    sp->name = name;
    sp->storage_class = sc_type;
    sp->next = NULL;
    sp->tp = (TYP *) xalloc(SZ_TYP);
    memset((char *)sp->tp, 0, SZ_TYP);
    sp->tp->type = ztype;
    sp->tp->lst.head = NULL;
    sp->tp->sname = sp->name;
    insert(sp, &tagtable);
    getsym();
    structbody(sp->tp, ztype);
#ifdef  GENERATE_DBX
    dbx_ident(sp);
#endif
    return sp;
}

void
declstruct(enum e_bt ztype)

/*
 * declare a structure or union type. ztype should be either bt_struct or
 * bt_union.
 */
{
    SYM            *sp;

    ++global_flag;

    if (lastst == id) {
        if ((sp = search(lastid, tagtable.head)) == NULL) {
            sp = (SYM *) xalloc(SZ_SYM);
            memset((char *)sp, 0, SZ_SYM);
            sp->name = litlate(lastid);
            sp->storage_class = sc_type;
            sp->next = NULL;
            sp->tp = (TYP *) xalloc(SZ_TYP);
            sp->tp->type = ztype;
            sp->tp->lst.head = NULL;
            sp->tp->sname = sp->name;
            getsym();
            if (lastst == begin) {
                insert(sp, &tagtable);
                getsym();
                structbody(sp->tp, ztype);
#ifdef  GENERATE_DBX
                dbx_ident(sp);
#endif
            }
            else {
                /*
                 * Incomplete tag OK: struct T;  struct T *p;
                 * typedef struct T Name;  (definition may come later)
                 */
                sp->tp->size = 0;
                insert(sp, &tagtable);
            }
        }
        else {
            if (!tag_is_local(sp)) {
                /*
                 * An outer scope's tag: struct S { ... } in a block
                 * declares a new type there, hiding the outer one.
                 */
                getsym();
                if (lastst == begin)
                    sp = new_tag_def(sp->name, ztype);
            }
            else if (sp->tp->size != 0) {
                getsym();
                if (lastst == begin) {
                    TYP            *dup;

                    /*
                     * A second body for a complete tag.  SAS/C takes it and
                     * keeps the first layout (a program's own struct
                     * sockaddr, then the TCP/IP SDK's); parse the body and
                     * discard it, warning if its size differs.
                     */
                    dup = (TYP *) xalloc(SZ_TYP);
                    memset((char *)dup, 0, SZ_TYP);
                    dup->type = ztype;
                    dup->sname = sp->name;
                    getsym();
                    structbody(dup, ztype);
                    if (dup->size != sp->tp->size || dup->type != sp->tp->type)
                        warning(ERR_DUPSYM, "tag redefined; first definition kept");
                }
            }
            else {
                sp->tp->type = ztype;
                sp->tp->lst.head = NULL;
                sp->storage_class = sc_type;
                sp->tp->sname = sp->name;
                getsym();
                if (lastst == begin) {
                    getsym();
                    structbody(sp->tp, ztype);
#ifdef  GENERATE_DBX
                    dbx_ident(sp);
#endif
                }
                else
                    sp->tp->size = 0;   /* still incomplete */
            }
        }
        head = sp->tp;
    }
    else {
        sp = (SYM *) xalloc(SZ_SYM);
        sp->name = NULL;
        sp->storage_class = sc_type;
        sp->next = NULL;
        sp->tp = (TYP *) xalloc(SZ_TYP);
        sp->tp->type = ztype;
        sp->tp->sname = NULL;
        sp->tp->lst.head = NULL;
        sp->tp->lst.tail = NULL;
        if (lastst != begin)
            error(ERR_INCOMPLETE, NULL);
        else {
            getsym();
            structbody(sp->tp, ztype);
#ifdef  GENERATE_DBX
            dbx_ident(sp);
#endif
        }
        head = sp->tp;
    }

    --global_flag;
}

void
structbody(tp, ztype)
    TYP            *tp;
    int             ztype;  /* enum e_bt - must be int (see prototype) */
{
    int             slc;

    if (tp == NULL) {
#if AC_DEBUG
        fprintf(AC_DIAG_STREAM, "DIAG -- NULL argument to structbody.\n" );
#endif
        return;
    }
    tp->lst.head = tp->lst.tail = NULL;
    slc = 0;
    tp->val_flag = 1;
    tp->size = -1;
    bf_bits_used = -1;
    bf_unit_bytes = 0;
    while (lastst != end) {
        if (ztype == bt_struct)
            slc += declare(&(tp->lst), sc_member, slc, ztype, sc_member);
        else
            slc = imax(slc, declare(&tp->lst, sc_member, 0, ztype, sc_member));
    }
    bf_bits_used = -1;
    bf_unit_bytes = 0;

    /*
     * The size of a structure includes padding, which should be a power
     * of 2 (for the implementation below
     */
    tp->size = (slc + AL_STRUCT - 1) & ~(AL_STRUCT - 1);
    getsym();
}

void
do_static_assert()
{
    long            val;
    char           *msg;
    int             assert_line;

    /*
     * C11/C23: _Static_assert(const-expr) or _Static_assert(const-expr, "msg");
     * static_assert is the same keyword spelling in AC.
     */
    assert_line = lineno;
    getsym();
    needpunc(openpa);
    val = intexpr();
    msg = NULL;
    if (lastst == comma) {
        getsym();
        if (lastst != sconst) {
            error(ERR_SYNTAX, "static_assert message must be a string literal");
            while (lastst != closepa && lastst != semicolon && lastst != (int) eof
                   && !fatal)
                getsym();
        } else {
            msg = NULL;
            while (lastst == sconst) {      /* "a" "b" */
                char           *old;

                old = msg;
                msg = (char *) xalloc((int) ((old ? strlen(old) : 0)
                                             + strlen(laststr) + 1));
                strcpy(msg, old ? old : "");
                strcat(msg, laststr);
                getsym();
            }
        }
    }
    needpunc(closepa);
    needpunc(semicolon);
    if (val == 0L) {
        if (msg == NULL)
            msg = "static assertion failed";
        {
            int             saved_line;

            saved_line = lineno;
            lineno = assert_line;
            error(ERR_STATICASSERT, msg);
            lineno = saved_line;
        }
    }
}

void
dodecl(defclass)
    int             defclass;   /* enum e_sc - must be int (see prototype) */
{
    TYP            *tp;

    for (;;) {
        if (fatal)
            return;
        switch (lastst) {
        case kw_static_assert:
            do_static_assert();
            break;
        case kw_alignas:
            /* Prefix form: alignas(8) int x; - stay in loop for the type. */
            parse_alignas();
            /*
             * parse_alignas always consumes the alignas token.  If the
             * following tokens are not a valid alignas(...), lastst may
             * still be unusable; avoid spinning forever on kw_alignas.
             */
            if (lastst == kw_alignas)
                getsym();
            break;
        case asmconst:
            addauto(asmstmt());
            break;
        case kw_typedef:
            if (defclass == sc_global)
                declare(&gsyms, sc_global, lc_static, bt_struct, defclass);
            else if (defclass == sc_auto)
                declare(&lsyms, sc_auto, lc_auto, bt_struct, defclass);
            else
                declare(&lsyms, sc_auto, 0, bt_struct, defclass);
            break;
        case kw_register:
            getsym();
            if (defclass != sc_auto && defclass != sc_member)
                error(ERR_ILLCLASS, NULL);
            goto do_decl;
        case kw_auto:
            getsym();
            if (defclass != sc_auto && defclass != sc_member)
                error(ERR_ILLCLASS, NULL);
            goto do_decl;
        case kw_const:
        case kw_volatile:
        case kw_inline:
        case kw_noreturn:
            /*
             * A storage class may follow (const static int x; inline
             * static int f()).  declare() applies the qualifiers.
             */
            decl_pre_qual = 0;
            while (lastst == kw_const || lastst == kw_volatile
                   || lastst == kw_inline || lastst == kw_noreturn) {
                if (lastst == kw_const)
                    decl_pre_qual |= QUAL_CONST;
                else if (lastst == kw_volatile)
                    decl_pre_qual |= QUAL_VOLATILE;
                getsym();
            }
            if (lastst == kw_static || lastst == kw_extern
                || lastst == kw_typedef || lastst == kw_register
                || lastst == kw_auto || lastst == kw_alignas)
                break;          /* round again, for the storage class */
            goto do_decl;
        case id:
            if ((tp = istypedef(&lsyms)) != NULL)
                goto do_decl;
            if ((tp = istypedef(&gsyms)) != NULL)
                goto do_decl;
            tp = tp;
            if (defclass == sc_auto)
                return;

            /* else fall through to declare    */
        case kw_char:
        case kw_int:
        case kw_short:
        case kw_unsigned:
        case kw_signed:
        case kw_long:
        case kw_bool:
        case kw_int8:
        case kw_uint8:
        case kw_int16:
        case kw_uint16:
        case kw_int32:
        case kw_uint32:
        case kw_int64:
        case kw_uint64:
        case kw_intptr:
        case kw_uintptr:
        case kw_intmax:
        case kw_uintmax:
        case kw_off_t:
        case kw_ssize_t:
        case kw_mode_t:
        case kw_time_t:
        case kw_size_t:
        case kw_typeof:
        case kw_restrict:
        case kw_asm:
        case kw_aligned:
        case kw_chip:
        case kw_far:
        case kw_near:
        case kw_fast:
        case kw_interrupt:
        case kw_regargs:
        case kw_stdargs:
        case kw_saveds:
        case kw_struct:
        case kw_union:
        case kw_enum:
        case kw_void:
        case kw_float:
        case kw_double:
        case kw_complex:
    do_decl:    if (defclass == sc_global)
                lc_static +=
                    declare(&gsyms, sc_global, lc_static, bt_struct, defclass);
            else if (defclass == sc_auto)
                lc_auto +=
                    declare(&lsyms, sc_auto, lc_auto, bt_struct, defclass);
            else
                declare(&lsyms, sc_auto, 0, bt_struct, defclass);
            break;
        case kw_static:
            getsym();
            if (defclass == sc_member)
                error(ERR_ILLCLASS, NULL);
            if (defclass == sc_auto)
                lc_static +=
                    declare(&lsyms, sc_static, lc_static, bt_struct, defclass);
            else
                lc_static +=
                    declare(&gsyms, sc_static, lc_static, bt_struct, defclass);
            break;
        case kw_extern:
            getsym();
            if (defclass == sc_member)
                error(ERR_ILLCLASS, NULL);
            ++global_flag;
            declare(&gsyms, sc_external, 0, bt_struct, defclass);
            --global_flag;
            break;
        default:
            decl_alignas = 0;
            return;
        }
    }
}

void
compile(void)

/*
 * main compiler routine. this routine parses all of the declarations using
 * declare which will call funcbody as functions are encountered.
 */
{
    if (autohead != NULL) {
        genstmt(autohead);
        flush_peep();
        autohead = autotail = NULL;
    }

#ifdef  GENERATE_DBX
    dbx_init();
#endif

    while (lastst != eof) {
        long            before;

        if (fatal)
            return;
        before = getsym_calls;
        dodecl(sc_global);
        /*
         * dodecl() returns without consuming a token it cannot start a
         * declaration with (e.g. stray `)` or `,` after a failed macro
         * expansion).  Skip it so file scope cannot spin forever.
         */
        if (getsym_calls == before && lastst != eof) {
            error(ERR_SYNTAX, NULL);
            getsym();
            continue;
        }
        /*
         * block() already reads the token after `}`.  Only consume a
         * leftover close-brace here so we do not skip `void` / STUB_*.
         */
        if (lastst == end)
            getsym();
        else if (lastst == semicolon)
            getsym();
    }

    if (autohead != NULL) {
        genstmt(autohead);
        flush_peep();
        autohead = autotail = NULL;
    }
    fdefer_flush();     /* functions held for later inlining (Func.c) */
    defer_flush();      /* the static functions something refers to */
    tent_flush();       /* BSS for tentative definitions never given a value */
    dumplits();
}

/*
 * File-scope objects declared without an initializer (C tentative
 * definitions).  Their BSS is emitted by tent_flush() at the end of the
 * file unless a later declaration gives them a value.
 */
struct tent_ent {
    SYM            *sp;
    int             pending;    /* still needs BSS */
};

static struct tent_ent *tent_tab = NULL;
static int      tent_n = 0;
static int      tent_cap = 0;

static int
tent_find(sp)
    SYM            *sp;
{
    int             i;

    for (i = 0; i < tent_n; i++) {
        if (tent_tab[i].sp == sp)
            return i;
    }
    return -1;
}

/*
 * An earlier file-scope declaration of the object sp names (global or
 * static, not extern), or NULL.  Only objects already seen through
 * tent_note/tent_defined qualify.
 */
static SYM *
tent_previous(sp)
    SYM            *sp;
{
    int             i;
    SYM            *old;

    if (sp == NULL || sp->name == NULL)
        return NULL;
    for (i = 0; i < tent_n; i++) {
        old = tent_tab[i].sp;
        if (old->name != NULL && strcmp(old->name, sp->name) == 0
            && old->storage_class == sp->storage_class)
            return old;
    }
    return NULL;
}

static void
tent_add(sp, pending)
    SYM            *sp;
    int             pending;
{
    struct tent_ent *nt;

    if (tent_n >= tent_cap) {
        tent_cap = tent_cap ? tent_cap * 2 : 64;
        nt = (struct tent_ent *) realloc((char *) tent_tab,
                    (unsigned) tent_cap * sizeof(struct tent_ent));
        if (nt == NULL) {
            fprintf(stderr, "AC: out of memory\n");
            exit(AC_FAIL);
        }
        tent_tab = nt;
    }
    tent_tab[tent_n].sp = sp;
    tent_tab[tent_n].pending = pending;
    tent_n++;
}

static void
tent_note(sp)
    SYM            *sp;
{
    if (tent_find(sp) < 0)
        tent_add(sp, 1);
}

static void
tent_defined(sp)
    SYM            *sp;
{
    int             i;

    i = tent_find(sp);
    if (i < 0)
        tent_add(sp, 0);
    else
        tent_tab[i].pending = 0;
}

static void
tent_flush()
{
    int             i;

    for (i = 0; i < tent_n; i++) {
        if (tent_tab[i].pending) {
            tent_tab[i].pending = 0;
            doinit_bss(tent_tab[i].sp);
        }
    }
    tent_n = 0;
}

int
declproto(TABLE *table)  /* table is the argument table for the function */

/*
 * process declarations of the form:
 * 
 * ( <type> [<decl>] [,<type> [<decl>]] ... )
 * 
 */

{
    SYM            *sp, *sp2;
    int             nbytes;
    int             preg;

    nbytes = 8;     /* return block */
    proto_ellipsis = 0;
    global_flag++;
    decl_in_parm++;
    preg = ASMREG_NONE;

    /*
     * ISO C: a parameter list that is exactly (void) means no parameters.
     * Do not invent a void-typed argument (broke main(void) / atexit decls).
     */
    if (lastst == kw_void) {
        getsym();
        if (lastst == closepa) {
            global_flag--;
            decl_in_parm--;
            return nbytes;
        }
        /*
         * void was the parameter type (e.g. void *p).  Mirror decl(kw_void)
         * and continue into the normal parameter body once.
         */
        head = tail = maketype(bt_long, 4);
        declid = NULL;
        decl1();
        goto declproto_one;
    }

    for (;;) {
        declid = NULL;

        /*
         * "..." ends the list (handled below).  Parsing it as a parameter
         * reused the previous type: f(char *s, ...) got a phantom second
         * char * parameter and every double argument was a mismatch.
         */
        if (lastst == ellipsis)
            break;

        decl_pending_asmreg = ASMREG_NONE;
        decl(&lsyms);   /* Set the base type of the variable */
        /* register __a0 (SAS/C __asm); taken before decl1() parses any
         * nested parameter list of a function-pointer parameter. */
        preg = decl_pending_asmreg;
        decl_pending_asmreg = ASMREG_NONE;
        decl1();

        if (head == NULL) {
            error(ERR_SYNTAX, "unknown type");
            break;
        }

declproto_one:
        /*
         * C89: parameter "array of T" adjusts to "pointer to T"
         * (including sized arrays like int a[10]).
         */
        if (head->type == bt_pointer && head->val_flag != 0) {
            head = copy_type(head);
            head->val_flag = 0;
            head->size = 4;
        }
        else if (head->type == bt_func || head->type == bt_ifunc)
            head = param_fn_pointer(head);

        sp = (SYM *) xalloc(SZ_SYM);
        sp->name = declid;
        sp->storage_class = sc_auto;
        sp->storage_type = sc_proto;
        sp->next = NULL;

        sp->value.i = nbytes;
        sp->tp = head;

        /* Float params match 8-byte push; keep char/short declared type. */
        if (sp->tp->type == bt_float) {
            sp->tp = maketype(bt_double, 8);
            sp->tp->kr_func = 1;        /* declared float: Func.c */
        }

        /*
         * Advance with type_size(), not raw tp->size.  Poisoned size (high
         * word set / zero) made every parameter share offset 8 - ac-self2
         * then did getopt(argc,argc) and hung on argv[0].
         */
        {
            int psz;

            if (sp->tp->type == bt_pointer && sp->tp->val_flag == 0)
                psz = 4;
            else {
                psz = type_size(sp->tp);
                if (psz <= 0)
                    psz = 4;
            }
            /*
             * Stack slots match the caller (parmlist pushes 4 for
             * char/short).  Keep declared char/short type for &/sizeof.
             */
            if (psz == 1 || psz == 2)
                nbytes += 4;
            else
                nbytes += psz;
        }

        sp2 = copysym(sp);
        asmreg_note(sp, preg);
        asmreg_note(sp2, preg);
        preg = ASMREG_NONE;

        insert(sp, &lsyms); /* Insert into the local symbols */
        insert(sp2, table); /* Insert into the function list */

        if (lastst != comma)
            break;
        getsym();
    }
    if (lastst == ellipsis) {
        proto_ellipsis = 1;
        getsym();
        if (lastst != closepa)
            error(ERR_SYNTAX, NULL);
    }

    global_flag--;
    decl_in_parm--;
    return nbytes;
}
