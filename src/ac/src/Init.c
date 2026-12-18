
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
 * $Log:	Init.c,v $
 * Revision 3.33  90/04/05  22:35:27  lionel
 * None.
 * 
 * Revision 3.32  90/02/03  16:24:40  lionel
 * None
 * 
 *------------------------------------------------------------------
 */

/*
 * Init.c
 * 
 * Initializes all sorts of nodes that go into the symbol table/parse tree.
 * Generate and initialize a node for an auto initialized variable.
 */

#include    <stdio.h>
#include    <stdlib.h>
#include    <string.h>
#include    "C.h"
#include    "Expr.h"
#include    "Gen.h"
#include    "Cglbdec.h"

/*
 * Safety caps against corrupt type sizes during self-host bootstrap.
 * BearSSL T0 bytecode tables are several thousand bytes; keep headroom.
 */
#define MAX_INIT_PAD 0x1000000L     /* 16M: char b[70000] got DS.b 4 at 64K */
#define MAX_INIT_ELEMS 16384

extern SYM     *gsearch();
extern TYP     *exprnc(), *asforcefit(), *deref(), *forcefit();
extern struct enode *bf_assign();
extern TYP      stdint;
extern void     opt4();
extern void     fdseg(), fbseg();   /* OutCode.c: -data=near far data */
extern int      near_far_type();
extern void     cdseg(), cbseg();   /* OutCode.c: __chip data */
extern int      memclass_type();
extern void     xdseg(), xbseg();   /* OutCode.c: __fast data */
extern long     intexpr(), stringlit(), stringlit_n();
extern int      icon_const_value();
extern char    *xalloc();
extern double   floatexpr();
extern int      fold_real_const();
extern int      ll_const_value();
extern struct enode *addrexpr();
extern struct enode *makenode();
extern struct amode *gen_expr();
extern TYP     *copy_type();

void    endinit();
static void init_pad();

/*
 * A char array from a string literal (C89 3.5.7): as many characters as
 * the array holds, then the NUL if it fits -- char a[2] = "ab" is legal
 * and has none.  Returns the bytes emitted; initarray zero-fills the
 * rest of a sized array.  An unsized array gets the string and its NUL
 * (sizeof "ab" is 3); an odd one is padded so the next object stays even.
 */
int
initstring(tp) 
    TYP            *tp;
{
    int             n, tsz, emitted;
    char           *p;

    tsz = type_size(tp);
    if (tsz <= 0)
        tsz = tp->size;
    if (tsz < 0)
        tsz = 0;
    n = 0;
    emitted = 0;
    while (lastst == sconst) {
        for (p = laststr; p < laststr + laststr_len; ++p) {
            if (tsz == 0 || emitted < tsz) {
                genbyte(*p);
                ++emitted;
            }
            ++n;
        }
        getsym();
    }
    if (tsz != 0 && n > tsz)
        error(ERR_INITSIZE, NULL);      /* no room even without the NUL */
    if (tsz == 0 || emitted < tsz) {
        genbyte(0);
        ++emitted;
    }
    if (tsz == 0 && (emitted & 1))
        genbyte(0);
    return( emitted );
}

int
initarray(tp)
    TYP            *tp;
{
    int             nbytes, num;

    nbytes = 0;
    if (lastst == begin) {
        getsym();   /* skip past the brace */
        if (lastst == sconst &&
            (tp->btp->type == bt_char || tp->btp->type == bt_uchar)) {
            nbytes = initstring(tp);
        }
        else {
            int ninit;

            ninit = 0;
            while (lastst != end) {
                if (++ninit > MAX_INIT_ELEMS) {
                    error(ERR_SYNTAX, NULL);
                    break;
                }
                if (lastst == openbr) {
                    /* C99 [index] = designator: forward only */
                    long            at;

                    getsym();
                    at = intexpr() * (long) type_size(tp->btp);
                    needpunc(closebr);
                    if (lastst == assign)
                        getsym();
                    else
                        error(ERR_PUNCT, NULL);
                    if (at < nbytes)
                        error(ERR_ILLINIT, "designated initializer out of order");
                    else if (at > nbytes) {
                        init_pad((long) nbytes, at);
                        nbytes = (int) at;
                    }
                }
                nbytes += inittype(tp->btp);
                if (lastst == comma)
                    getsym();
                else if (lastst != end) {
                    error(ERR_PUNCT, NULL);
                    getsym();
                }
            }
        }
        getsym();   /* skip closing brace */
    }
    else if (lastst == cconst &&
         (tp->btp->type == bt_char || tp->btp->type == bt_uchar)) {
        nbytes = 1;
        genbyte( ival );
        getsym();
    }
    else if (lastst == sconst &&
         (tp->btp->type == bt_char || tp->btp->type == bt_uchar)) {
        nbytes = initstring(tp);
    }
    else if (lastst != semicolon && lastst != end && lastst != comma
             && type_size(tp) > 0 && type_size(tp->btp) > 0) {
        /*
         * C89 3.5.7 brace elision: an array inside an aggregate given
         * without its own braces takes as many initializers from the
         * enclosing list as it has elements, e.g. a struct whose only
         * member is ULONG md_Init[19] (ROMTag data tables) initialized
         * as { 0xE000, 8, ... }.  The rest stay for the next member.
         */
        int             nel, i;

        nel = type_size(tp) / type_size(tp->btp);
        for (i = 0; i < nel; i++) {
            nbytes += inittype(tp->btp);
            if (i + 1 >= nel || lastst != comma)
                break;
            getsym();
            if (lastst == end)
                break;
        }
    }
    else if (lastst != semicolon)
        error(ERR_ILLINIT, NULL);
    {
        int tsz;

        /* Prefer type_size(): recovers count*elemsize if tp->size is bare. */
        tsz = type_size(tp);
        if (tsz <= 0)
            tsz = tp->size;
        if (nbytes < tsz) {
            num = tsz - nbytes;
            if (num > MAX_INIT_PAD || tsz > MAX_INIT_PAD)
                num = 0;
            if (num & 1) {  /* Only generate even amounts of storage */
                genbyte(0);
                --num;
            }
            if (num > 0)
                genstorage((int) num);
            nbytes = tsz;
        }
        else if (tsz != 0 && nbytes > tsz)
            error(ERR_INITSIZE, NULL);  /* too many initializers */
    }
    nl();
    return nbytes;
}

/*
 * Pad static data with zeros from offset `from' up to `to' (both within
 * one object).  Odd leading byte first so DS.b stays word-aligned.
 */
static void
init_pad(from, to)
    long            from, to;
{
    long            num;

    num = to - from;
    if (num <= 0 || num > MAX_INIT_PAD)
        return;
    if ((from & 1) && num > 0) {
        genbyte(0);
        --num;
    }
    while (num > 0 && num < 4) {
        genbyte(0);
        --num;
    }
    if (num & 1) {
        genbyte(0);
        --num;
    }
    if (num > 0)
        genstorage((int) num);
}

/*
 * C99 6.7.8 designator `.member =' inside a braced struct initializer.
 * Static data is emitted in order, so a designator may only move
 * forward (or name the member that is next anyway).  Returns the member,
 * or NULL after reporting an error.
 */
static SYM *
init_designated_member(tp, nbytes)
    TYP            *tp;
    int             nbytes;
{
    SYM            *mp;

    getsym();       /* skip the dot */
    if (lastst != id) {
        error(ERR_IDEXPECT, NULL);
        return NULL;
    }
    for (mp = tp->lst.head; mp != NULL; mp = mp->next)
        if (mp->name != NULL && strcmp(mp->name, lastid) == 0)
            break;
    getsym();
    if (mp == NULL) {
        error(ERR_UNDEFINED, NULL);
        return NULL;
    }
    if (lastst == assign)
        getsym();
    else
        error(ERR_PUNCT, NULL);
    if (tp->type != bt_union && mp->value.i < nbytes) {
        error(ERR_ILLINIT, "designated initializer out of order");
        return NULL;
    }
    return mp;
}

int
initstruct(tp)
    TYP            *tp;
{
    SYM            *sp, *mp;
    int             nbytes;
    int             seen;
    int             nmembers;

    if (seen = (lastst == begin))
        needpunc(begin);

    nbytes = 0;
    nmembers = 0;
    sp = tp->lst.head;  /* start at top of symbol table */

    while (sp != NULL || (seen && nmembers > 0 && lastst == comma)) {
        if (++nmembers > MAX_INIT_ELEMS)
            break;
        if (nmembers > 1) {
            if (lastst == end)
                break;
            if (lastst == comma)
                getsym();
            if (lastst == end)
                break;
        }
        else if (seen && lastst == end)
            break;              /* {} */
        if (seen && lastst == dot) {
            mp = init_designated_member(tp, nbytes);
            if (mp == NULL)
                break;
            if (tp->type == bt_union && nbytes > 0) {
                error(ERR_ILLINIT, "second union member initialized");
                break;
            }
            sp = mp;
        }
        else if (sp == NULL)
            break;              /* trailing comma; checked below */
        if (SYM_IS_BF(sp->value.i)) {
            /*
             * Bitfields share 32-bit units (SYM_BF_*, Expr.c bf_assign):
             * the members of one unit go into one long.  Each was written
             * whole as its declared type before, which moved every later
             * member.
             */
            int             unit;
            unsigned long   acc, m;
            int             w;

            unit = SYM_BF_BYTE(sp->value.i);
            while (nbytes < unit) {
                genbyte(0);
                ++nbytes;
            }
            acc = 0;
            for (;;) {
                w = SYM_BF_WID(sp->value.i);
                m = w >= 32 ? 0xFFFFFFFFUL : (1UL << w) - 1UL;
                acc |= ((unsigned long) intexpr() & m)
                    << SYM_BF_POS(sp->value.i);
                sp = sp->next;
                if (sp == NULL || !SYM_IS_BF(sp->value.i)
                    || SYM_BF_BYTE(sp->value.i) != unit
                    || lastst != comma || tp->type == bt_union)
                    break;
                getsym();
                if (lastst == end || lastst == dot)
                    break;
                ++nmembers;
            }
            genlong((long) acc);
            nbytes = unit + 4;
            /* members of the unit left out are zero */
            while (sp != NULL && SYM_IS_BF(sp->value.i)
                   && SYM_BF_BYTE(sp->value.i) == unit)
                sp = sp->next;
            if (tp->type == bt_union)
                sp = NULL;
            continue;
        }
        if (nbytes < sp->value.i) {
            /*
             * Reject corrupt member offsets before genbyte loops explode.
             */
            if (sp->value.i > tp->size
                || sp->value.i - nbytes > tp->size
                || sp->value.i - nbytes > MAX_INIT_PAD)
                sp->value.i = nbytes;
            while (nbytes < sp->value.i) {  /* align properly */
                genbyte(0);
                ++nbytes;
            }
        }
        nbytes += inittype(sp->tp);
        sp = sp->next;
        if (tp->type == bt_union)
            sp = NULL;          /* one member only, unless designated */
    }
    if (nbytes < tp->size) {
        int pad;

        pad = tp->size - nbytes;
        if (pad > MAX_INIT_PAD || tp->size > MAX_INIT_PAD)
            pad = 0;
        if (pad > 0)
            genstorage(pad);
    }
    if (seen) {
        if (lastst == comma)
            getsym();
        needpunc(end);
    }
    nl();
    return tp->size;
}

int
initchar()
{
    int             i;

    i = (int) intexpr();
    genbyte(i);
    return 1;
}

int
initshort()
{
    genword((long) intexpr());
    return 2;
}

int
initlong()
{
    TYP            *tp;
    struct enode   *node;
    struct enode   *ep;
    SYM            *sp;
    int             offset;
    long            val;

    /*
     * long/unsigned data init: a 32-bit constant expression (STACK_NEEDED
     * * 2) or an address constant (&sym, lab, sym+off).  opt0 will not
     * fold 32*1024, so icon_const_value walks the tree; addrexpr() is
     * not used (it re-parses and rejects en_mul).
     */
    tp = exprnc(&node);
    if (tp != NULL && node != NULL) {
        opt0(&node);
        if (node->nodetype == en_icon) {
            genlong(node->v.i);
            return 4;
        }
        if (icon_const_value(node, &val)) {
            genlong(val);
            return 4;
        }
        {
            long            hi;

            if (fold_real_const(node, &hi, &val)) {
                genlong(val);
                return 4;
            }
        }
        ep = node;
        switch (ep->nodetype) {
        case en_l_ref:
        case en_ul_ref:
        case en_w_ref:
        case en_uw_ref:
        case en_b_ref:
        case en_ub_ref:
            ep = ep->v.p[0];
        }
        if (ep->nodetype == en_icon)
            genlong(ep->v.i);
        else if (ep->nodetype == en_labcon)
            gen_labref((int) ep->v.i, 0);
        else if (ep->nodetype == en_add || ep->nodetype == en_sub) {
            if (ep->v.p[0]->nodetype != en_nacon
                && ep->v.p[0]->nodetype != en_labcon)
                swap_nodes(ep);
            if (ep->v.p[0]->nodetype != en_nacon
                && ep->v.p[0]->nodetype != en_labcon)
                error(ERR_IDEXPECT, NULL);
            else if (ep->v.p[0]->nodetype == en_labcon) {
                offset = (int) ICON16L((long) ep->v.p[1]->v.i);
                if (ep->nodetype == en_add)
                    gen_labref((int) ep->v.p[0]->v.i, offset);
                else
                    gen_labref((int) ep->v.p[0]->v.i, -offset);
            } else if ((sp = gsearch(ep->v.p[0]->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.p[0]->v.sp);
            else if (sp->storage_class == sc_auto)
                error(ERR_NOINIT, NULL);
            else if (ep->v.p[1]->nodetype != en_icon)
                error(ERR_SYNTAX, "offset is not constant");
            else {
                offset = (int) ICON16L((long) ep->v.p[1]->v.i);
                if (ep->nodetype == en_add)
                    genref(sp, offset);
                else
                    genref(sp, -offset);
            }
        } else if (ep->nodetype == en_nacon) {
            if ((sp = gsearch(ep->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.sp);
            else if (sp->storage_class == sc_auto)
                error(ERR_NOINIT, NULL);
            else
                genref(sp, 0);
        } else
            error(ERR_SYNTAX, "integer or address constant expected");
        return 4;
    }
    error(ERR_SYNTAX, "integer or address constant expected");
    return 4;
}

/*
 * Emit an 8-byte long long initializer (m68k big-endian: high then low).
 */
int
initlonglong()
{
    TYP            *tp;
    struct enode   *node;
    long            hi;
    long            lo;

    tp = exprnc(&node);
    if (tp != NULL && node != NULL) {
        opt4(&node);
        if (node->nodetype == en_icon) {
            lo = node->v.i;
            if (node->size == 8 && node->v.p[1] != NULL
                && node->v.p[1]->nodetype == en_icon)
                hi = node->v.p[1]->v.i;
            else if (node->signedflag && lo < 0)
                hi = -1L;
            else
                hi = 0L;
            genlong(hi);
            genlong(lo);
            return 8;
        }
        if (ll_const_value(node, &hi, &lo)
            || fold_real_const(node, &hi, &lo)) {
            genlong(hi);
            genlong(lo);
            return 8;
        }
    }
    error(ERR_SYNTAX, NULL);
    genlong(0L);
    genlong(0L);
    return 8;
}

/*
 * A C99 complex initialised from an expression (1.0 + 2.0 * I,
 * CMPLX(1, 2), 3.0): folded to its two parts (IntExpr.c cconst_value).
 * Braces ({1.0, 2.0}) go through initstruct as for a struct.
 */
int
initcomplex(tp)
    TYP            *tp;
{
    TYP            *tp2;
    struct enode   *node;
    double          re, im;
    extern TYP     *cplx_conv(), *complex_type();
    extern int      cconst_value();

    re = im = 0.0;
    tp2 = exprnc(&node);
    if (tp2 == NULL || cplx_conv(&node, complex_type(2), tp2) == NULL
        || !cconst_value(node, &re, &im))
        error(ERR_SYNTAX, "complex constant expected");
    if (tp->cplx == 1) {
        gensingle(re);
        gensingle(im);
        return 8;
    }
    gendouble(re);
    gendouble(im);
    return 16;
}

int
initsingle()
{
    gensingle((double) floatexpr());
    return 4;
}

int
initdouble()
{
    gendouble((double) floatexpr());
    return 8;
}

int
initpointer()
{
    SYM            *sp;
    struct enode   *ep;
    int             offset;
    int             seen;

    if (seen = (lastst == begin))
        getsym();

    if ((ep = addrexpr()) == NULL)
        error(ERR_SYNTAX, NULL);
    else if (ep->nodetype == en_icon)
        genlong(ep->v.i);
    else if (ep->nodetype == en_labcon)
        gen_labref((int) ep->v.i, 0);
    else if (ep->nodetype == en_add || ep->nodetype == en_sub) {
        if (ep->v.p[0]->nodetype != en_nacon &&
            ep->v.p[0]->nodetype != en_labcon)
            swap_nodes(ep);
        if (ep->v.p[0]->nodetype != en_nacon &&
            ep->v.p[0]->nodetype != en_labcon)
            error(ERR_IDEXPECT, NULL);
        else {
            if (ep->v.p[0]->nodetype == en_labcon) {
                offset = (int)ICON16L((long)ep->v.p[1]->v.i);
                if (ep->nodetype == en_add)
                    gen_labref((int) ep->v.p[0]->v.i, offset);
                else
                    gen_labref((int) ep->v.p[0]->v.i, -offset);
            }
            else if ((sp = gsearch(ep->v.p[0]->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.p[0]->v.sp);
            else {
                if (sp->storage_class == sc_auto)
                    error(ERR_NOINIT, NULL);
                else if (ep->v.p[1]->nodetype != en_icon)
                    error(ERR_SYNTAX, NULL);
                else {
                    offset = (int)ICON16L((long)ep->v.p[1]->v.i);
                    if (ep->nodetype == en_add)
                        genref(sp, offset);
                    else
                        genref(sp, -offset);
                }
            }
        }
    }
    else if (ep->nodetype == en_nacon) {
        if ((sp = gsearch(ep->v.sp)) == NULL)
            error(ERR_UNDEFINED, ep->v.p[0]->v.sp);
        else {
            if (sp->storage_class == sc_auto)
                error(ERR_NOINIT, NULL);
            else
                genref(sp, 0);
        }
    }
    else
        error(ERR_SYNTAX, NULL);
    endinit();

    if (seen)
        needpunc(end);

    return 4;       /* pointers are 4 bytes long */
}

void
endinit()
{
    if (lastst != comma && lastst != semicolon && lastst != end) {
        error(ERR_PUNCT, NULL);
        while (lastst != comma && lastst != semicolon &&
               lastst != end && lastst != eof)
            getsym();
    }
}

int
inittype(tp)
    TYP            *tp;
{
    int             nbytes;

    if (tp == NULL)
        return(0);

    /* C89 3.5.7: a scalar initializer may be enclosed in braces. */
    if (lastst == begin && tp->type != bt_struct && tp->type != bt_union
        && !(tp->type == bt_pointer && tp->val_flag)) {
        getsym();
        nbytes = inittype(tp);
        if (lastst == comma)
            getsym();
        needpunc(end);
        return nbytes;
    }

    switch (tp->type) {

    case bt_char:
    case bt_uchar:
    case bt_bool:
        nbytes = initchar();
        break;
    case bt_short:
    case bt_ushort:
        nbytes = initshort();
        break;
    case bt_enum:
        /* Same width as int (type_size / F.3.9); not a 16-bit short. */
        nbytes = initlong();
        break;
    case bt_float:
        nbytes = initsingle();
        break;
    case bt_double:
        nbytes = initdouble();
        break;
    case bt_pointer:
        if (tp->val_flag) {
            nbytes = initarray(tp);
            if (nbytes > tp->size) {
                tp->size = nbytes;
            }
        }
        else
            nbytes = initpointer();
        break;
    case bt_long:
    case bt_unsigned:
        nbytes = initlong();
        break;
    case bt_longlong:
    case bt_ulonglong:
        nbytes = initlonglong();
        break;
    case bt_struct:
    case bt_union:
        if (IS_CPLX(tp) && lastst != begin)
            nbytes = initcomplex(tp);
        else
            nbytes = initstruct(tp);
        break;
    default:
        error(ERR_NOINIT, NULL);
        nbytes = 0;
    }
    return nbytes;
}

static void     doinit2();

void
doinit(sp)
    SYM            *sp;
{
    doinit2(sp, lastst == assign, 1);
}

/* Storage in the BSS for a tentative definition (Decl.c tent_flush). */
void
doinit_bss(sp)
    SYM            *sp;
{
    doinit2(sp, 0, 0);
}

static void
doinit2(sp, has_init, from_source)
    SYM            *sp;
    int             has_init;
    int             from_source;    /* 0: tent_flush, no tokens to check */
{
    int             align;
    int             sz;

    if (memclass_type(sp->tp) == MEM_CHIP) {
        if (has_init)
            cdseg();    /* __chip: a chip-memory hunk (absolute addressing) */
        else
            cbseg();
    }
    else if (memclass_type(sp->tp) == MEM_FAST) {
        if (has_init)
            xdseg();    /* __fast: a fast-memory hunk (absolute addressing) */
        else
            xbseg();
    }
    else if (OPT_REF(OPT_OFF_DataNear) && near_far_type(sp->tp)) {
        if (has_init)
            fdseg();    /* -data=near: __far / __chip stay absolute */
        else
            fbseg();
    }
    else if (has_init)
        dseg();     /* initialize into data segment */
    else
        bseg();     /* generate storage in the bss  */

    nl();           /* start a new line in object */
    /*
     * Word-align before the label in this section.  After a 1-byte
     * BSS object (e.g. optsign), the next long/pointer (optarg) must
     * be even or A68k reports "Alignment error" on move.l.
     * Fall back to size: if alignment() wrongly returns 1 for a
     * multi-byte object, still emit CNOP 0,2.
     */
    align = 1;
    if (sp->tp != NULL) {
        align = alignment(sp->tp);
        if (align <= 1) {
            sz = type_size(sp->tp);
            if (sz >= 2)
                align = 2;
        }
    }
    if (align > 1)
        genalignment(align);
    if (sp->storage_class == sc_static)
        put_label((long) (sp->value.i));
    else
        gen_strlab(sp->name);
    if (!has_init) {
        /* Use type_size(): arrays are bt_pointer+val_flag, not 4 bytes. */
        sz = type_size(sp->tp);
        if (sz > MAX_INIT_PAD || sz < 0)
            sz = 0;
        /*
         * Never emit a BSS/data label with no DS.b - A68k/Blink then
         * produce load files LoadSeg rejects ("not executable").
         */
        if (sz <= 0 && sp->tp != NULL && sp->tp->type != bt_func
            && sp->tp->type != bt_ifunc && sp->tp->type != bt_void)
            sz = 4;
        if (sz > 0)
            genstorage(sz);
    }
    else {
        getsym();
        inittype(sp->tp);
    }
    nl();
    if (from_source)
        endinit();
}


/*
 * Emit seed = rhs as an auto init statement (st_expr assignment).
 * base_off is the frame offset of the object (like sp->value.i).
 */
/*
 * An unsized local array (T a[] = { ... }) learns its size only after
 * the list is read, but each element store is made relative to the
 * object's provisional frame offset as it is read.  While auto_track is
 * set, the object-relative en_autocon nodes the stores use are kept so
 * auto_init_brace can move them, with the object, below the frame bytes
 * already in use.  auto_last_n is the element count of the outermost
 * array list doinitauto_brace read last.
 */
struct auto_tgt {
    struct enode   *ep;
    struct auto_tgt *next;
};
static struct auto_tgt *auto_tgts = NULL;
static int      auto_track = 0;
static long     auto_last_n = 0;

/*
 * The object a brace list initializes: its members are addressed as
 * object + offset, the way Expr.c writes s.m.  A member's own frame
 * offset looked like a scalar local to the allocator, which kept it in
 * a register while the struct was read through its address.
 */
static long     auto_obj_base;
static int      auto_obj_set = 0;

static struct enode *
auto_target(off)
    long            off;
{
    struct enode   *ep, *ic;
    struct auto_tgt *t;
    long            base;

    base = auto_obj_set ? auto_obj_base : off;
    ep = makenode(en_autocon, base, NULL);
    if (auto_track) {
        t = (struct auto_tgt *) xalloc(sizeof(struct auto_tgt));
        t->ep = ep;
        t->next = auto_tgts;
        auto_tgts = t;
    }
    if (off != base) {
        ic = makenode(en_icon, off - base, NULL);
        ic->constflag = 1;
        ep = makenode(en_add, ep, ic);
        ep->constflag = 0;
    }
    return ep;
}

static void
auto_assign_scalar(base_off, tp, ep_rhs, tp_rhs)
    long            base_off;
    TYP            *tp;
    struct enode   *ep_rhs;
    TYP            *tp_rhs;
{
    struct enode   *ep1;
    struct snode   *snp;

    if (tp == NULL || ep_rhs == NULL)
        return;
    snp = (struct snode *) xalloc(sizeof(struct snode));
    snp->stype = st_expr;
    ep1 = auto_target(icon_unpoison(base_off));
    ep1->constflag = 0;
    tp = deref(&ep1, tp);
    if (tp_rhs == NULL || !lvalue(ep1))
        error(ERR_LVALUE, NULL);
    else {
        asforcefit(&ep1, tp, &ep_rhs, tp_rhs);
        snp->exp = makenode(en_assign, ep1, ep_rhs);
        snp->next = NULL;
        addauto(snp);
    }
}

/*
 * A bitfield member of a local: its SYM value packs byte, position and
 * width (SYM_BF_ENC), so it is stored as Expr.c stores s.f - through an
 * en_ul_ref lvalue marked size 256+width, signedflag position.  Using the
 * packed value as a frame offset wrote 4 bytes through a wild pointer
 * (Mbed TLS PSA_KEY_DERIVATION_OPERATION_INIT in ssl_compute_master).
 */
static void
auto_assign_bitfield(base_off, msp, ep_rhs, tp_rhs)
    long            base_off;
    SYM            *msp;
    struct enode   *ep_rhs;
    TYP            *tp_rhs;
{
    struct enode   *ep1;
    struct snode   *snp;

    if (ep_rhs == NULL || tp_rhs == NULL)
        return;
    snp = (struct snode *) xalloc(sizeof(struct snode));
    snp->stype = st_expr;
    ep1 = auto_target(icon_unpoison(base_off)
                      + (long) SYM_BF_BYTE(msp->value.i));
    ep1->constflag = 0;
    ep1 = makenode(en_ul_ref, ep1, NULL);
    ep1->size = (short) (256 + SYM_BF_WID(msp->value.i));
    ep1->signedflag = (short) SYM_BF_POS(msp->value.i);
    (void) forcefit(NULL, &stdint, &ep_rhs, tp_rhs);
    snp->exp = bf_assign(ep1, ep_rhs);
    snp->next = NULL;
    addauto(snp);
}

/*
 * C99: brace initializer for an automatic aggregate (array/struct).
 * Walks '{' ... '}' and emits per-member/element assignments.
 */
static int      auto_read_string();
static void     auto_emit_string();
static int      is_char_array();

static int
doinitauto_brace(base_off, tp)
    long            base_off;
    TYP            *tp;
{
    int             seen;
    int             full;               /* every byte given a value */
    int             n;
    long            elsz;
    SYM            *msp;
    TYP            *tp2;
    struct enode   *ep2;

    if (tp == NULL)
        return 0;
    seen = 0;
    full = 1;
    if (lastst == begin) {
        seen = 1;
        getsym();
    }

    if (is_char_array(tp) && lastst == sconst) {        /* d[5] = "ab" */
        auto_emit_string(base_off, auto_read_string(), type_size(tp));
        if (seen) {
            if (lastst == comma)
                getsym();
            needpunc(end);
        }
        return 1;
    }

    if (tp->type == bt_pointer && tp->val_flag != 0) {
        /* array */
        elsz = (long) type_size(tp->btp);
        if (elsz <= 0)
            elsz = 4;
        n = 0;
        while (lastst != end && lastst != eof) {
            if (n > MAX_INIT_ELEMS) {
                error(ERR_SYNTAX, NULL);
                break;
            }
            if (lastst == begin
                || (tp->btp != NULL
                    && (tp->btp->type == bt_struct
                        || tp->btp->type == bt_union
                        || (tp->btp->type == bt_pointer
                            && tp->btp->val_flag != 0))))
                full &= doinitauto_brace(base_off + n * elsz, tp->btp);
            else {
                tp2 = exprnc(&ep2);
                auto_assign_scalar(base_off + n * elsz, tp->btp, ep2, tp2);
            }
            n++;
            if (lastst == comma)
                getsym();
            else if (lastst != end)
                break;
        }
        if ((long) n * elsz < (long) type_size(tp))
            full = 0;
        auto_last_n = (long) n;
    }
    else if (tp->type == bt_struct || tp->type == bt_union) {
        msp = tp->lst.head;
        n = 0;
        while (msp != NULL && lastst != end && lastst != eof) {
            if (++n > MAX_INIT_ELEMS)
                break;
            if (lastst == begin
                || (msp->tp != NULL
                    && (msp->tp->type == bt_struct
                        || msp->tp->type == bt_union
                        || (msp->tp->type == bt_pointer
                            && msp->tp->val_flag != 0))))
                full &= doinitauto_brace(base_off + (long) msp->value.i,
                                         msp->tp);
            else if (SYM_IS_BF(msp->value.i)) {
                tp2 = exprnc(&ep2);
                auto_assign_bitfield(base_off, msp, ep2, tp2);
            }
            else {
                tp2 = exprnc(&ep2);
                auto_assign_scalar(base_off + (long) msp->value.i,
                    msp->tp, ep2, tp2);
            }
            msp = msp->next;
            if (lastst == comma)
                getsym();
            else if (lastst != end)
                break;
        }
        /* members left out, or a union (one member may be shorter) */
        if (msp != NULL || tp->type == bt_union)
            full = 0;
    }
    else {
        tp2 = exprnc(&ep2);
        auto_assign_scalar(base_off, tp, ep2, tp2);
    }

    if (seen) {
        if (lastst == comma)
            getsym();
        needpunc(end);
    }
    return full;
}

/* call name(a0, a1, a2) as an init statement (a0 is the first argument) */
static void
auto_call3(name, a0, a1, a2)
    char           *name;
    struct enode   *a0, *a1, *a2;
{
    struct enode   *args;
    struct snode   *snp;

    args = makenode(en_void, (long) a0, NULL);
    args = makenode(en_void, (long) a1, args);
    args = makenode(en_void, (long) a2, args);
    snp = (struct snode *) xalloc(sizeof(struct snode));
    snp->stype = st_expr;
    snp->exp = makenode(en_fcall, (long) makenode(en_nacon, (long) name, NULL),
                        makenode(en_info, (long) args, NULL));
    snp->next = NULL;
    addauto(snp);
}

/* concatenated string literal tokens into buf; returns the length */
static char     auto_strbuf[4 * MAX_STLP1];

static int
auto_read_string()
{
    int             n;
    char           *p;

    n = 0;
    while (lastst == sconst) {
        for (p = laststr; p < laststr + laststr_len; ++p) {
            if (n < (int) sizeof(auto_strbuf) - 1)
                auto_strbuf[n++] = *p;
            else
                error(ERR_INITSIZE, NULL);
        }
        getsym();
    }
    auto_strbuf[n] = '\0';
    return n;
}

/*
 * The char array of tsz bytes at frame offset off from the string just
 * read (n characters): copy the pooled literal, the NUL if it fits, and
 * zero the rest, with __builtin_memcpy / __builtin_memset -- AC expands
 * them in place (Builtins.c).  This used to assign the literal's address.
 */
static void
auto_emit_string(off, n, tsz)
    long            off;
    int             n, tsz;
{
    int             copy;
    long            lab;

    if (n > tsz)
        error(ERR_INITSIZE, NULL);
    copy = n + 1 < tsz ? n + 1 : tsz;
    lab = stringlit_n(auto_strbuf, n);
    if (copy > 0)
        auto_call3("__builtin_memcpy", auto_target(off),
                   makenode(en_labcon, lab, NULL),
                   makenode(en_icon, (long) copy, NULL));
    if (tsz > copy)
        auto_call3("__builtin_memset",
                   auto_target(off + copy),
                   makenode(en_icon, 0L, NULL),
                   makenode(en_icon, (long) (tsz - copy), NULL));
}

/* a char array type (string-initializable) */
static int
is_char_array(tp)
    TYP            *tp;
{
    return tp != NULL && tp->type == bt_pointer && tp->val_flag
        && tp->btp != NULL
        && (tp->btp->type == bt_char || tp->btp->type == bt_uchar);
}

/*
 * char a[N] = "str" or {"str"} in a function.  An unsized array takes the
 * string's size: sp moves down by the frame bytes returned.
 */
static int
auto_init_string(sp, braced)
    SYM            *sp;
    int             braced;             /* the '{' is already read */
{
    int             n, tsz, extra;

    n = auto_read_string();
    if (braced) {
        if (lastst == comma)
            getsym();
        needpunc(end);
    }
    extra = 0;
    tsz = type_size(sp->tp);
    if (tsz <= 0) {
        tsz = n + 1;
        sp->tp = copy_type(sp->tp);
        sp->tp->size = tsz;
        extra = (tsz + 1) & ~1;
        sp->value.i -= extra;
    }
    auto_emit_string((long) sp->value.i, n, tsz);
    return extra;
}

/*
 * A local aggregate from a brace list.  Members it leaves out are zero
 * (C89 3.5.7): clear the object first, and drop the clear again when
 * the list gave every element and member a value.  open: the '{' is
 * already read.
 */
static int
auto_init_brace(sp, open)
    SYM            *sp;
    int             open;
{
    struct snode   *prev, *clr;
    struct auto_tgt *t;
    long            size, elsz, extra;
    int             full, unsized;

    prev = autotail;
    clr = NULL;
    size = (long) type_size(sp->tp);
    unsized = size <= 0 && sp->tp != NULL && sp->tp->type == bt_pointer
        && sp->tp->val_flag != 0 && sp->tp->btp != NULL;
    if (unsized) {
        auto_tgts = NULL;
        auto_track = 1;
        auto_last_n = 0;
    }
    if (size > 0) {
        auto_call3("__builtin_memset",
                   makenode(en_autocon, (long) sp->value.i, NULL),
                   makenode(en_icon, 0L, NULL),
                   makenode(en_icon, size, NULL));
        clr = autotail;
    }
    auto_obj_base = (long) sp->value.i;
    auto_obj_set = 1;
    full = doinitauto_brace((long) sp->value.i, sp->tp);
    auto_obj_set = 0;
    if (open) {
        if (lastst == comma)
            getsym();
        needpunc(end);
    }
    if (unsized) {
        /*
         * Size the array from its list, move it below the frame bytes in
         * use (the caller adds the returned bytes to the frame), and
         * clear it first when an element was left partly unset.
         */
        auto_track = 0;
        elsz = (long) type_size(sp->tp->btp);
        size = auto_last_n * elsz;
        extra = (size + 1) & ~1L;
        sp->tp = copy_type(sp->tp);
        sp->tp->size = (int) size;
        sp->value.i -= extra;
        for (t = auto_tgts; t != NULL; t = t->next)
            t->ep->v.i -= extra;
        auto_tgts = NULL;
        if (!full && size > 0) {
            auto_call3("__builtin_memset",
                       makenode(en_autocon, (long) sp->value.i, NULL),
                       makenode(en_icon, 0L, NULL),
                       makenode(en_icon, size, NULL));
            clr = autotail;
            if (clr != NULL && clr != (prev == NULL ? autohead : prev->next)) {
                /* move the clear ahead of the element stores */
                struct snode   *q;

                for (q = (prev == NULL ? autohead : prev->next);
                     q != NULL && q->next != clr; q = q->next)
                    ;
                if (q != NULL) {
                    q->next = NULL;
                    autotail = q;
                    if (prev == NULL) {
                        clr->next = autohead;
                        autohead = clr;
                    }
                    else {
                        clr->next = prev->next;
                        prev->next = clr;
                    }
                }
            }
        }
        return (int) extra;
    }
    if (clr != NULL && full) {
        if (prev == NULL)
            autohead = clr->next;
        else
            prev->next = clr->next;
        if (autotail == clr)
            autotail = prev;
    }
    return 0;
}

/* Returns the frame bytes an unsized local array still needs. */
int
doinitauto(sp)
    SYM            *sp;
{
    TYP            *tp1, *tp2;
    struct enode   *ep1, *ep2;
    struct snode   *snp;
    int             braced;

    if (lastst != assign || sp->storage_class != sc_auto)
        return 0;

    getsym();       /* We found an auto initialized variable */

    /* char a[] = "str" / {"str"} */
    if (is_char_array(sp->tp)) {
        if (lastst == sconst)
            return auto_init_string(sp, 0);
        if (lastst == begin) {
            getsym();
            if (lastst == sconst)
                return auto_init_string(sp, 1);
            return auto_init_brace(sp, 1);              /* {'a', 'b'} */
        }
    }

    /*
     * C99: local aggregate brace initializers (BearSSL PRF seed chunks).
     */
    if (lastst == begin && sp->tp != NULL
        && (sp->tp->type == bt_struct || sp->tp->type == bt_union
            || (sp->tp->type == bt_pointer && sp->tp->val_flag != 0))) {
        return auto_init_brace(sp, 0);
    }

    snp = (struct snode *) xalloc(sizeof(struct snode));
    snp->stype = st_expr;

    ep1 = makenode(en_autocon, icon_unpoison(sp->value.i), NULL);
    ep1->constflag = 0;

    tp1 = sp->tp;
    tp1 = deref(&ep1, tp1);

    braced = (lastst == begin);     /* int a = { 3 }; (C89 3.5.7) */
    if (braced)
        getsym();
    tp2 = exprnc(&ep2);
    if (braced) {
        if (lastst == comma)
            getsym();
        needpunc(end);
    }

    if (tp2 == 0 || !lvalue(ep1))
        error(ERR_LVALUE, NULL);
    else {
        /* T t = u; as the assignment t = u: the source is an object too */
        if ((tp2->type == bt_struct || tp2->type == bt_union)
            && ep2 != NULL && ep2->nodetype != en_m_ref)
            tp2 = deref(&ep2, tp2);
        tp1 = asforcefit(&ep1, tp1, &ep2, tp2);
        ep1 = makenode(en_assign, ep1, ep2);
        snp->exp = ep1;
        snp->next = NULL;
        addauto(snp);
    }
    return 0;
}

/*
 * C99 compound literal (T){ ... } inside a function: an unnamed auto
 * object, set up by the same code as a local's brace initializer.  The
 * initializing statements become comma operands ahead of the object, so
 * they run where the literal is evaluated.  lastst is '{'.  Returns the
 * object as nameref would: the address for an aggregate or array, an
 * lvalue for a scalar.
 */
extern int      in_function;
extern int      lc_auto;
int             lc_complit = 0;     /* frame bytes in use by literals */
extern int      alignment();

struct enode   *
compound_literal(tp)
    TYP            *tp;
{
    SYM             tmp;
    struct snode   *ahead, *atail, *s;
    struct enode   *ep, *ep2, *res;
    TYP            *tp2;
    long            size;
    int             al, braced, base;

    if (!in_function) {
        error(ERR_SYNTAX, "compound literal outside a function");
        return NULL;
    }
    size = (long) type_size(tp);
    if (size <= 0) {
        error(ERR_SYNTAX, "compound literal of unknown size");
        return NULL;
    }
    al = alignment(tp);
    if (al < 2 && size > 1)
        al = 2;
    if (al < 1)
        al = 1;
    /*
     * Below every object placed so far: lc_auto, and lc_complit, which
     * declare() raises past a local whose initializer is being read.
     */
    base = lc_auto > lc_complit ? lc_auto : lc_complit;
    base += (int) ((size + 1) & ~1L);
    while (safe_lmod((long) base, (long) al) != 0)
        base++;
    lc_complit = base;
    if (base > lc2_auto)
        lc2_auto = base;

    memset((char *) &tmp, 0, sizeof(tmp));
    tmp.name = "";
    tmp.tp = tp;
    tmp.storage_class = sc_auto;
    tmp.value.i = -(long) base;

    ahead = autohead;
    atail = autotail;
    autohead = autotail = NULL;

    if (tp->type == bt_struct || tp->type == bt_union
        || (tp->type == bt_pointer && tp->val_flag != 0)) {
        if (is_char_array(tp)) {
            getsym();
            if (lastst == sconst)
                (void) auto_init_string(&tmp, 1);
            else
                auto_init_brace(&tmp, 1);
        } else
            auto_init_brace(&tmp, 0);
        res = makenode(en_autocon, tmp.value.i, NULL);
    } else {
        /* (int){ 5 }: one expression, braces optional per 3.5.7 */
        braced = (lastst == begin);
        if (braced)
            getsym();
        ep = makenode(en_autocon, tmp.value.i, NULL);
        tp2 = deref(&ep, tp);
        if (exprnc(&ep2) != NULL) {
            s = (struct snode *) xalloc(sizeof(struct snode));
            memset((char *) s, 0, sizeof(struct snode));
            s->stype = st_expr;
            (void) asforcefit(&ep, tp2, &ep2, tp);
            s->exp = makenode(en_assign, ep, ep2);
            addauto(s);
        }
        if (braced) {
            if (lastst == comma)
                getsym();
            needpunc(end);
        }
        res = makenode(en_autocon, tmp.value.i, NULL);
        (void) deref(&res, tp);
    }

    /* (init1, (init2, ... object)) */
    {
        struct enode   *list[256];
        int             n;

        n = 0;
        for (s = autohead; s != NULL; s = s->next) {
            if (s->stype != st_expr || n >= 256) {
                error(ERR_SYNTAX, "compound literal initializer too complex");
                break;
            }
            if (s->exp != NULL)
                list[n++] = s->exp;
        }
        while (n > 0)
            res = makenode(en_void, list[--n], res);
    }
    autohead = ahead;
    autotail = atail;
    return res;
}
