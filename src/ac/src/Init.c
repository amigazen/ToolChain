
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
 * Initializers (C99 6.7.8).
 *
 * One walk over the initializer list serves static data and locals:
 * init_elem(), init_braced() and init_list() find the offset of each
 * scalar, with nested designators (.p.a = 1, [2].b = 3) in any order, and
 * brace elision.  The value goes to a leaf: for a local, an assignment
 * statement (auto_assign_scalar); for static data, bytes at that offset
 * of an image (struct sdata) that is written out when the list is done,
 * as DC directives cannot go back.
 */

struct sref {                   /* an address in static data */
    struct sref    *next;
    long            off;
    SYM            *sp;         /* NULL: label lab */
    int             lab;
    int             add;
};

struct sdata {
    unsigned char  *b;          /* the bytes, big-endian */
    unsigned char  *k;          /* SK_*: what starts at this byte */
    long            len;        /* end of the last item */
    long            size;       /* of the object */
    long            cap;
    struct sref    *refs, *rtail;
};

#define SK_NONE     0           /* nothing given: zero */
#define SK_BYTE     1
#define SK_WORD     2
#define SK_LONG     3
#define SK_DOUBLE   4
#define SK_REF      5
#define SK_MORE     6           /* inside the item before it */

/* A static compound literal, written out after the object that uses it. */
struct slitobj {
    struct slitobj *next;
    long            lab;
    TYP            *tp;
    struct sdata    img;
};

static struct sdata *sd;        /* the image being filled */
static long     sd_at;          /* where the next leaf goes */
static struct slitobj *lits = NULL;

static int      init_on = 0;    /* an initializer list is being read */
static int      init_auto = 0;  /* ... for a local */
static int      init_full;      /* ... and it gave every byte a value */
static long     init_count;     /* elements in the array list just read */
static int      comma_held;     /* a list ended after reading its comma */
static TYP     *held_tp = NULL; /* an expression read ahead */
static struct enode *held_ep;

static void     init_elem(), init_braced(), init_list(), init_leaf();
static void     auto_assign_scalar(), auto_assign_bitfield();
static struct enode *auto_target();
static int      is_char_array();
static int      auto_read_string();
static void     auto_emit_string(), auto_call3();
extern void     near_label();       /* OutCode.c: -data=near */

/* exprnc(), or the expression init_elem() read to see its type */
TYP            *
init_exprnc(node)
    struct enode  **node;
{
    TYP            *tp;

    if (held_tp != NULL) {
        tp = held_tp;
        *node = held_ep;
        held_tp = NULL;
        return tp;
    }
    return exprnc(node);
}

static void
sd_init(d)
    struct sdata   *d;
{
    d->b = d->k = NULL;
    d->len = d->size = d->cap = 0;
    d->refs = d->rtail = NULL;
}

static void
sd_need(n)
    long            n;
{
    unsigned char  *nb, *nk;
    long            cap;

    if (n <= sd->cap)
        return;
    cap = sd->cap * 2;
    if (cap < n)
        cap = n;
    if (cap < 64)
        cap = 64;
    nb = (unsigned char *) malloc((size_t) cap);
    nk = (unsigned char *) malloc((size_t) cap);
    if (nb == NULL || nk == NULL) {
        fprintf(stderr, "AC: out of memory\n");
        exit(AC_FAIL);
    }
    memset((char *) nb, 0, (size_t) cap);
    memset((char *) nk, 0, (size_t) cap);
    if (sd->cap > 0) {
        memcpy((char *) nb, (char *) sd->b, (size_t) sd->cap);
        memcpy((char *) nk, (char *) sd->k, (size_t) sd->cap);
        free((char *) sd->b);
        free((char *) sd->k);
    }
    sd->b = nb;
    sd->k = nk;
    sd->cap = cap;
}

/* no item may start before at and end after it: make one into bytes */
static void
sd_split(at)
    long            at;
{
    long            i;

    if (at >= sd->cap || sd->k[at] != SK_MORE)
        return;
    for (i = at; i > 0 && sd->k[i] == SK_MORE; i--)
        ;
    do
        sd->k[i++] = SK_BYTE;
    while (i < sd->cap && sd->k[i] == SK_MORE);
}

/* forget what was given for n bytes: a later initializer replaces it */
static void
sd_clear(at, n)
    long            at, n;
{
    if (at >= sd->cap)
        return;
    if (at + n > sd->cap)
        n = sd->cap - at;
    sd_split(at);
    sd_split(at + n);
    memset((char *) sd->b + at, 0, (size_t) n);
    memset((char *) sd->k + at, SK_NONE, (size_t) n);
}

/* an item of n bytes at sd_at; hi is for n == 8 only */
static void
sd_put(kind, n, hi, lo)
    int             kind, n;
    long            hi, lo;
{
    int             i;
    long            v;

    sd_need(sd_at + n);
    sd_split(sd_at);
    sd_split(sd_at + n);
    v = lo;
    for (i = n - 1; i >= 0; i--) {
        sd->b[sd_at + i] = (unsigned char) (v & 0xff);
        sd->k[sd_at + i] = i == 0 ? kind : SK_MORE;
        v >>= 8;
        if (n - i == 4)
            v = hi;
    }
    sd_at += n;
    if (sd_at > sd->len)
        sd->len = sd_at;
}

static void
s_byte(v)
    int             v;
{
    sd_put(SK_BYTE, 1, 0L, (long) v);
}

static void
s_word(v)
    long            v;
{
    sd_put(SK_WORD, 2, 0L, v);
}

static void
s_long(v)
    long            v;
{
    sd_put(SK_LONG, 4, 0L, v);
}

static void
s_single(d)
    double          d;
{
    extern long     single_bits();

    sd_put(SK_LONG, 4, 0L, single_bits(d));
}

static void
s_double(d)
    double          d;
{
    unsigned int    w[2];
    extern void     dbl_words();

    dbl_words(&d, w);
    sd_put(SK_DOUBLE, 8, (long) w[0], (long) w[1]);
}

static void
s_addref(sp, lab, add)
    SYM            *sp;
    int             lab, add;
{
    struct sref    *r;

    for (r = sd->refs; r != NULL && r->off != sd_at; r = r->next)
        if (sd->rtail->off < sd_at) {
            r = NULL;           /* past them all, as usual */
            break;
        }
    if (r == NULL) {
        r = (struct sref *) xalloc(sizeof(struct sref));
        r->off = sd_at;
        r->next = NULL;
        if (sd->refs == NULL)
            sd->refs = r;
        else
            sd->rtail->next = r;
        sd->rtail = r;
    }
    r->sp = sp;
    r->lab = lab;
    r->add = add;
    sd_put(SK_REF, 4, 0L, 0L);
}

static void
s_ref(sp, add)
    SYM            *sp;
    int             add;
{
    s_addref(sp, 0, add);
}

static void
s_labref(lab, add)
    int             lab, add;
{
    s_addref((SYM *) NULL, lab, add);
}

/* the bit-field unit at `at' is now acc; field is where the value went */
static void
sd_bits(at, acc, field, whole)
    long            at;
    unsigned long   acc, field;
    int             whole;      /* a 4-byte unit */
{
    int             i, n;

    if (whole && (sd->k[at] == SK_NONE || sd->k[at] == SK_LONG)) {
        sd_at = at;
        sd_put(SK_LONG, 4, 0L, (long) acc);
        return;
    }
    for (i = 0; i < 4; i++) {
        n = 24 - 8 * i;
        if ((field >> n) & 0xff) {
            sd_at = at + i;
            sd_put(SK_BYTE, 1, 0L, (long) ((acc >> n) & 0xff));
        }
    }
}

static long
sd_be(p, n)
    unsigned char  *p;
    int             n;
{
    unsigned long   v;

    v = 0;
    while (n-- > 0)
        v = (v << 8) | *p++;
    if (v & 0x80000000UL)
        return -(long) (0xffffffffUL - v) - 1L;
    return (long) v;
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
    if (from & 1) {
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

/* write the image out and free it */
static void
sd_flush(d)
    struct sdata   *d;
{
    long            i, j;
    struct sref    *r;

    r = d->refs;
    for (i = 0; i < d->len; ) {
        switch (d->k[i]) {
        case SK_BYTE:
            genbyte((int) d->b[i]);
            i++;
            break;
        case SK_WORD:
            genword(sd_be(d->b + i, 2));
            i += 2;
            break;
        case SK_LONG:
            genlong(sd_be(d->b + i, 4));
            i += 4;
            break;
        case SK_DOUBLE:
            genlong(sd_be(d->b + i, 4));
            genlong(sd_be(d->b + i + 4, 4));
            i += 8;
            break;
        case SK_REF:
            /* in offset order, unless designators went back */
            if (r == NULL || r->off != i)
                for (r = d->refs; r != NULL && r->off != i; r = r->next)
                    ;
            if (r != NULL) {
                if (r->sp != NULL)
                    genref(r->sp, r->add);
                else
                    gen_labref(r->lab, r->add);
                r = r->next;
            }
            i += 4;
            break;
        default:
            for (j = i; j < d->len && d->k[j] == SK_NONE; j++)
                ;
            if (j == i)         /* never: inside an item */
                j++;
            init_pad(i, j);
            i = j;
            break;
        }
    }
    init_pad(i, d->size);
    nl();
    if (d->cap > 0) {
        free((char *) d->b);
        free((char *) d->k);
    }
    d->cap = d->len = 0;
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

#define IS_ARRAY(tp) ((tp)->type == bt_pointer && (tp)->val_flag != 0)

/*
 * A char array from a string literal (C89 3.5.7): as many characters as
 * the array holds, then the NUL if it fits -- char a[2] = "ab" is legal
 * and has none.  An unsized array gets the string and its NUL.
 */
static void
init_string(off, tp)
    long            off;
    TYP            *tp;
{
    int             n, tsz;
    char           *p;

    tsz = type_size(tp);
    if (init_auto) {
        auto_emit_string(off, auto_read_string(), tsz);
        return;
    }
    if (tsz > 0)
        sd_clear(off, (long) tsz);
    sd_at = off;
    n = 0;
    while (lastst == sconst) {
        for (p = laststr; p < laststr + laststr_len; ++p) {
            if (tsz <= 0 || n < tsz)
                s_byte(*p);
            ++n;
        }
        getsym();
    }
    if (tsz > 0 && n > tsz)
        error(ERR_INITSIZE, NULL);      /* no room even without the NUL */
    if (tsz <= 0 || n < tsz)
        s_byte(0);
    init_count = (long) n + 1;
}

/*
 * Step to the next item of a list: 1 with it as the current token, 0 at
 * the end of the list.  A list without braces reads the comma to see
 * whether a designator (for an enclosing list) follows; comma_held then
 * tells the enclosing list that it is gone.
 */
static int
init_more()
{
    if (comma_held)
        comma_held = 0;
    else if (lastst == comma)
        getsym();
    else
        return 0;
    return lastst != end;
}

/* the member of tp called lastid, or the anonymous one it is in */
static SYM     *
init_member(tp)
    TYP            *tp;
{
    SYM            *mp;
    long            off;
    extern SYM     *member_find();

    for (mp = tp->lst.head; mp != NULL; mp = mp->next)
        if (mp->name != NULL && strcmp(mp->name, lastid) == 0)
            return mp;
    for (mp = tp->lst.head; mp != NULL; mp = mp->next)
        if (mp->name != NULL && mp->name[0] == '\0'
            && member_find(lastid, mp->tp, &off) != NULL)
            return mp;
    return NULL;
}

/* after a designator: the value, or a designator further in */
static void
init_designated(off, tp)
    long            off;
    TYP            *tp;
{
    if (lastst == dot || lastst == openbr) {
        init_list(off, tp, 2);
        return;
    }
    if (lastst == assign)
        getsym();
    else
        error(ERR_PUNCT, NULL);
    init_elem(off, tp);
}

/* element from of an array again as elements from + 1 .. to */
static void
init_repeat(off, tp, from, to)
    long            off;
    TYP            *tp;
    long            from, to;
{
    long            sz, i, j;
    struct enode   *ep;
    struct sref    *r;
    TYP            *t;

    sz = (long) type_size(tp);
    for (i = from + 1; i <= to; i++) {
        if (init_auto) {
            ep = auto_target(off + from * sz);
            if (IS_ARRAY(tp))
                auto_call3("__builtin_memcpy", auto_target(off + i * sz), ep,
                           makenode(en_icon, sz, NULL));
            else {
                t = deref(&ep, tp);
                auto_assign_scalar(off + i * sz, tp, ep, t);
            }
            continue;
        }
        sd_need(off + (i + 1) * sz);
        sd_clear(off + i * sz, sz);
        for (j = 0; j < sz; j++) {
            if (sd->k[off + from * sz + j] == SK_REF) {
                for (r = sd->refs; r != NULL && r->off != off + from * sz + j;
                     r = r->next)
                    ;
                sd_at = off + i * sz + j;
                if (r != NULL)
                    s_addref(r->sp, r->lab, r->add);
            }
            sd->b[off + i * sz + j] = sd->b[off + from * sz + j];
            sd->k[off + i * sz + j] = sd->k[off + from * sz + j];
        }
        if (off + (i + 1) * sz > sd->len)
            sd->len = off + (i + 1) * sz;
    }
}

/* skip the rest of a list that has gone wrong, up to its } */
static void
init_skip()
{
    int             depth;

    depth = 0;
    while (lastst != eof && lastst != semicolon) {
        if (lastst == begin)
            depth++;
        else if (lastst == end && depth-- == 0)
            break;
        getsym();
    }
    comma_held = 0;
}

/*
 * The items of an array, struct or union at off.  mode 0: no braces of
 * its own, it takes as many items as it has members (C89 3.5.7 brace
 * elision).  1: up to the closing brace.  2: like 0, but starting at the
 * designator that is the current token.
 */
static void
init_list(off, tp, mode)
    long            off;
    TYP            *tp;
    int             mode;
{
    long            n, last, count, elsz, most;
    int             arr, given;
    SYM            *mp;

    arr = IS_ARRAY(tp);
    if (!arr && tp->type != bt_struct && tp->type != bt_union) {
        error(ERR_ILLINIT, "designator for a scalar");
        init_skip();
        return;
    }
    n = most = 0;
    count = elsz = 0;
    mp = NULL;
    if (arr) {
        elsz = (long) type_size(tp->btp);
        if (elsz <= 0) {
            error(ERR_INCOMPLETE, NULL);
            init_skip();
            return;
        }
        count = type_size(tp) / elsz;
        if (count <= 0)
            count = 0x7fffffffL;
    }
    else {
        mp = tp->lst.head;
        if (tp->type == bt_union)
            init_full = 0;      /* one member may be shorter */
    }
    if (mode == 2)
        init_full = 0;
    given = 0;
    if (mode != 1 || lastst != end) {
        for (;;) {
            if (arr && (mode == 1 || (mode == 2 && !given))
                && lastst == openbr) {
                getsym();
                n = last = intexpr();
                if (lastst == ellipsis) {       /* GNU [a ... b] */
                    getsym();
                    last = intexpr();
                }
                needpunc(closebr);
                if (n < 0 || last < n || last >= count) {
                    error(ERR_INITSIZE, NULL);
                    init_skip();
                    break;
                }
                init_full = 0;
                init_designated(off + n * elsz, tp->btp);
                init_repeat(off, tp->btp, n, last);
                n = last;
            }
            else if (!arr && lastst == dot && mode != 0
                     && (mode == 1 || !given)) {
                getsym();
                if (lastst != id && lastid[0] == '\0') {
                    error(ERR_IDEXPECT, NULL);
                    init_skip();
                    break;
                }
                mp = init_member(tp);
                if (mp == NULL) {
                    error(ERR_NOMEMBER, lastid);
                    init_skip();
                    break;
                }
                init_full = 0;
                if (tp->type == bt_union && given && !init_auto)
                    sd_clear(off, (long) type_size(tp));
                if (mp->name[0] == '\0') {
                    /* it is in an anonymous member: read .name there */
                    ungetsym();
                    lastst = dot;
                    init_list(off + (long) mp->value.i, mp->tp, 2);
                }
                else {
                    getsym();
                    if (SYM_IS_BF(mp->value.i)) {
                        needpunc(assign);
                        init_leaf(off, mp->tp, mp);
                    }
                    else
                        init_designated(off + (long) mp->value.i, mp->tp);
                }
            }
            else if (arr ? n >= count : mp == NULL) {
                /* only a braced list gets here: an empty struct, or excess */
                error(ERR_INITSIZE, NULL);
                init_skip();
                break;
            }
            else if (arr)
                init_elem(off + n * elsz, tp->btp);
            else if (SYM_IS_BF(mp->value.i))
                init_leaf(off, mp->tp, mp);
            else
                init_elem(off + (long) mp->value.i, mp->tp);
            given = 1;
            if (arr) {
                if (++n > most)
                    most = n;
            }
            else
                mp = tp->type == bt_union ? NULL : mp->next;
            if (mode != 1 && (arr ? n >= count : mp == NULL))
                break;
            if (!init_more())
                break;
            if (mode != 1 && (lastst == dot || lastst == openbr)) {
                comma_held = 1;
                break;
            }
        }
    }
    if (arr) {
        if (most < count)
            init_full = 0;
        init_count = most;
    }
    else if (mp != NULL)
        init_full = 0;
}

/* { ... } for the object at off; open: the { is already read */
static void
init_braced(off, tp, open)
    long            off;
    TYP            *tp;
    int             open;
{
    if (!open)
        getsym();
    if (is_char_array(tp) && lastst == sconst)
        init_string(off, tp);
    else if (IS_ARRAY(tp) || tp->type == bt_struct || tp->type == bt_union) {
        if (!init_auto && type_size(tp) > 0)
            sd_clear(off, (long) type_size(tp));
        init_list(off, tp, 1);
    }
    else if (lastst != end)
        init_elem(off, tp);     /* C89 3.5.7: a scalar may be in braces */
    if (init_more())
        error(ERR_INITSIZE, NULL);
    if (lastst != end)
        init_skip();
    needpunc(end);
}

/* the static compound literal the address expression ep is, or NULL */
static struct slitobj *
lit_of(ep)
    struct enode   *ep;
{
    struct slitobj *lp;

    if (ep != NULL && ep->nodetype == en_m_ref)
        ep = ep->v.p[0];
    if (ep == NULL || ep->nodetype != en_labcon)
        return NULL;
    for (lp = lits; lp != NULL; lp = lp->next)
        if (lp->lab == ep->v.i)
            return lp;
    return NULL;
}

/* one initializer, for the object of type tp at off */
static void
init_elem(off, tp)
    long            off;
    TYP            *tp;
{
    struct slitobj *lp;
    struct sref    *r;
    struct enode   *ep;
    TYP            *t;
    long            i, n;

    if (tp == NULL)
        return;
    if (lastst == begin && held_tp == NULL) {
        init_braced(off, tp, 0);
        return;
    }
    if (is_char_array(tp) && lastst == sconst && held_tp == NULL) {
        init_string(off, tp);
        return;
    }
    if (IS_CPLX(tp)) {
        init_leaf(off, tp, (SYM *) NULL);
        return;
    }
    if (tp->type == bt_struct || tp->type == bt_union) {
        /*
         * A struct expression, or the value of the first member of one
         * without braces?  The type tells, so read the expression.
         */
        if (held_tp == NULL && lastst != sconst
            && (init_auto || lastst == openpa)) {
            t = exprnc(&ep);
            if (t == NULL) {
                error(ERR_EXPREXPECT, NULL);
                init_skip();
                return;
            }
            held_tp = t;
            held_ep = ep;
        }
        t = held_tp;
        if (t != NULL && t->type == tp->type && !IS_CPLX(t)
            && type_size(t) == type_size(tp)) {
            ep = held_ep;
            held_tp = NULL;
            if (init_auto) {
                auto_assign_scalar(off, tp, ep, t);
                return;
            }
            /* static: only a compound literal is constant (GNU C) */
            lp = lit_of(ep);
            if (lp == NULL) {
                error(ERR_SYNTAX, "constant expected");
                return;
            }
            n = lp->img.len;
            sd_need(off + (long) type_size(tp));
            sd_clear(off, (long) type_size(tp));
            for (r = lp->img.refs; r != NULL; r = r->next)
                if (lp->img.k[r->off] == SK_REF) {
                    sd_at = off + r->off;
                    s_addref(r->sp, r->lab, r->add);
                }
            for (i = 0; i < n; i++) {
                sd->b[off + i] = lp->img.b[i];
                sd->k[off + i] = lp->img.k[i];
            }
            if (off + n > sd->len)
                sd->len = off + n;
            return;
        }
        init_list(off, tp, 0);
        return;
    }
    if (IS_ARRAY(tp)) {
        if (type_size(tp) <= 0) {
            error(ERR_ILLINIT, NULL);
            init_skip();
            return;
        }
        init_list(off, tp, 0);
        return;
    }
    init_leaf(off, tp, (SYM *) NULL);
}

/* write out the compound literals the last static object used */
static void
lits_flush()
{
    struct slitobj *lp;
    int             al;

    while ((lp = lits) != NULL) {
        lits = lp->next;
        dseg();
        nl();
        al = alignment(lp->tp);
        if (al <= 1)
            al = 2;
        genalignment(al);
        put_label(lp->lab);
        if (lp->img.size <= 0)
            lp->img.size = 2;
        sd_flush(&(lp->img));
    }
}

/*
 * Read the initializer of a static object into d (lastst is its first
 * token).  An array of unknown size gets its type here.
 */
static void
static_image(tpp, d)
    TYP           **tpp;
    struct sdata   *d;
{
    TYP            *tp;
    struct sdata   *o_sd;
    int             o_on, o_auto, o_full, o_comma;
    long            o_count, o_at, size;

    tp = *tpp;
    o_sd = sd;
    o_at = sd_at;
    o_on = init_on;
    o_auto = init_auto;
    o_full = init_full;
    o_comma = comma_held;
    o_count = init_count;

    sd_init(d);
    sd = d;
    sd_at = 0;
    init_on = 1;
    init_auto = 0;
    comma_held = 0;
    init_count = 0;
    init_elem(0L, tp);
    size = (long) type_size(tp);
    if (size <= 0 && IS_ARRAY(tp)) {
        size = init_count * (long) type_size(tp->btp);
        tp = copy_type(tp);
        tp->size = (int) size;
        *tpp = tp;
        if (is_char_array(tp) && (size & 1))
            size++;             /* the next object stays even */
    }
    d->size = size;

    sd = o_sd;
    sd_at = o_at;
    init_on = o_on;
    init_auto = o_auto;
    init_full = o_full;
    comma_held = o_comma;
    init_count = o_count;
}

int
initchar()
{
    int             i;

    i = (int) intexpr();
    s_byte(i);
    return 1;
}

/* C99 6.3.1.2: 1 for any value but zero */
void
initbool()
{
    TYP            *tp;
    struct enode   *node;
    long            hi, lo;
    int             v;
    extern int      real_const_value();
    double          d;

    v = 1;                      /* an address */
    tp = init_exprnc(&node);
    if (tp == NULL || node == NULL)
        error(ERR_SYNTAX, NULL);
    else {
        opt0(&node);
        if (real_const_value(node, &d))
            v = d != 0.0;
        else if (icon_const_value(node, &lo))
            v = U32(lo) != 0;
        else if (ll_const_value(node, &hi, &lo))
            v = (U32(hi) | U32(lo)) != 0;
    }
    s_byte(v);
}

int
initshort()
{
    s_word((long) intexpr());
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
    tp = init_exprnc(&node);
    if (tp != NULL && node != NULL) {
        opt0(&node);
        if (node->nodetype == en_icon) {
            s_long(node->v.i);
            return 4;
        }
        if (icon_const_value(node, &val)) {
            s_long(val);
            return 4;
        }
        {
            long            hi;

            if (fold_real_const(node, &hi, &val)) {
                s_long(val);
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
            s_long(ep->v.i);
        else if (ep->nodetype == en_labcon)
            s_labref((int) ep->v.i, 0);
        else if (ep->nodetype == en_add || ep->nodetype == en_sub) {
            if (ep->v.p[0]->nodetype != en_nacon
                && ep->v.p[0]->nodetype != en_labcon)
                swap_nodes(ep);
            if (ep->v.p[0]->nodetype != en_nacon
                && ep->v.p[0]->nodetype != en_labcon)
                error(ERR_IDEXPECT, NULL);
            else if (ep->v.p[0]->nodetype == en_labcon) {
                offset = (int) ep->v.p[1]->v.i;
                if (ep->nodetype == en_add)
                    s_labref((int) ep->v.p[0]->v.i, offset);
                else
                    s_labref((int) ep->v.p[0]->v.i, -offset);
            } else if ((sp = gsearch(ep->v.p[0]->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.p[0]->v.sp);
            else if (sp->storage_class == sc_auto)
                error(ERR_NOINIT, NULL);
            else if (ep->v.p[1]->nodetype != en_icon)
                error(ERR_SYNTAX, "offset is not constant");
            else {
                offset = (int) ep->v.p[1]->v.i;
                if (ep->nodetype == en_add)
                    s_ref(sp, offset);
                else
                    s_ref(sp, -offset);
            }
        } else if (ep->nodetype == en_nacon) {
            if ((sp = gsearch(ep->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.sp);
            else if (sp->storage_class == sc_auto)
                error(ERR_NOINIT, NULL);
            else
                s_ref(sp, 0);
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

    tp = init_exprnc(&node);
    if (tp != NULL && node != NULL) {
        opt4(&node);
        if (node->nodetype == en_icon) {
            lo = node->v.i;
            if (node->size == 8 && node->v.p[1] != NULL
                && node->v.p[1]->nodetype == en_icon)
                hi = node->v.p[1]->v.i;
            /* the folded node may say signed; its type decides */
            else if (node->signedflag && lo < 0 && tp->type != bt_unsigned
                     && tp->type != bt_ulonglong && tp->type != bt_pointer)
                hi = -1L;
            else
                hi = 0L;
            s_long(hi);
            s_long(lo);
            return 8;
        }
        /* 3 * 100u: a 32-bit tree */
        if (tp->type != bt_longlong && tp->type != bt_ulonglong
            && icon_const_value(node, &lo)) {
            if (tp->type == bt_unsigned || tp->type == bt_ulong
                || tp->type == bt_pointer)
                hi = 0L;
            else
                hi = (lo & 0x80000000L) ? -1L : 0L;
            s_long(hi);
            s_long(lo);
            return 8;
        }
        if (ll_const_value(node, &hi, &lo)
            || fold_real_const(node, &hi, &lo)) {
            s_long(hi);
            s_long(lo);
            return 8;
        }
    }
    error(ERR_SYNTAX, NULL);
    s_long(0L);
    s_long(0L);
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
    tp2 = init_exprnc(&node);
    if (tp2 == NULL || cplx_conv(&node, complex_type(2), tp2) == NULL
        || !cconst_value(node, &re, &im))
        error(ERR_SYNTAX, "complex constant expected");
    if (tp->cplx == 1) {
        s_single(re);
        s_single(im);
        return 8;
    }
    s_double(re);
    s_double(im);
    return 16;
}

int
initsingle()
{
    s_single((double) floatexpr());
    return 4;
}

int
initdouble()
{
    s_double((double) floatexpr());
    return 8;
}

int
initpointer()
{
    SYM            *sp;
    struct enode   *ep;
    int             offset;

    if ((ep = addrexpr()) == NULL)
        error(ERR_SYNTAX, NULL);
    else if (ep->nodetype == en_icon)
        s_long(ep->v.i);
    else if (ep->nodetype == en_labcon)
        s_labref((int) ep->v.i, 0);
    else if (ep->nodetype == en_add || ep->nodetype == en_sub) {
        if (ep->v.p[0]->nodetype != en_nacon &&
            ep->v.p[0]->nodetype != en_labcon)
            swap_nodes(ep);
        if (ep->v.p[0]->nodetype != en_nacon &&
            ep->v.p[0]->nodetype != en_labcon)
            error(ERR_IDEXPECT, NULL);
        else {
            if (ep->v.p[0]->nodetype == en_labcon) {
                offset = (int) ep->v.p[1]->v.i;
                if (ep->nodetype == en_add)
                    s_labref((int) ep->v.p[0]->v.i, offset);
                else
                    s_labref((int) ep->v.p[0]->v.i, -offset);
            }
            else if ((sp = gsearch(ep->v.p[0]->v.sp)) == NULL)
                error(ERR_UNDEFINED, ep->v.p[0]->v.sp);
            else {
                if (sp->storage_class == sc_auto)
                    error(ERR_NOINIT, NULL);
                else if (ep->v.p[1]->nodetype != en_icon)
                    error(ERR_SYNTAX, NULL);
                else {
                    offset = (int) ep->v.p[1]->v.i;
                    if (ep->nodetype == en_add)
                        s_ref(sp, offset);
                    else
                        s_ref(sp, -offset);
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
                s_ref(sp, 0);
        }
    }
    else
        error(ERR_SYNTAX, NULL);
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

/*
 * One value: a scalar, a complex number, or the bit-field bf of the
 * struct at off.
 */
static void
init_leaf(off, tp, bf)
    long            off;
    TYP            *tp;
    SYM            *bf;
{
    TYP            *tp2;
    struct enode   *ep2;

    if (init_auto) {
        int             braced;

        braced = bf != NULL && lastst == begin;
        if (braced)
            getsym();
        tp2 = init_exprnc(&ep2);
        if (tp2 == NULL)
            error(ERR_EXPREXPECT, NULL);
        else if (bf != NULL)
            auto_assign_bitfield(off, bf, ep2, tp2);
        else
            auto_assign_scalar(off, tp, ep2, tp2);
        if (braced)
            needpunc(end);
        return;
    }
    if (bf != NULL) {
        /*
         * Bitfields share 32-bit units (SYM_BF_*, Expr.c bf_assign): put
         * the value into the unit's long, with the fields already there.
         */
        unsigned long   acc, m;
        long            at;
        int             w, i, braced;

        braced = lastst == begin;
        if (braced)
            getsym();
        at = off + (long) SYM_BF_BYTE(bf->value.i);
        sd_need(at + 4);
        acc = 0;
        for (i = 0; i < 4; i++)
            acc = (acc << 8) | sd->b[at + i];
        w = SYM_BF_WID(bf->value.i);
        if (w == 0)
            w = 32;
        m = w >= 32 ? 0xFFFFFFFFUL : (1UL << w) - 1UL;
        acc &= ~(m << SYM_BF_POS(bf->value.i));
        acc |= ((unsigned long) intexpr() & m) << SYM_BF_POS(bf->value.i);
        sd_bits(at, acc, m << SYM_BF_POS(bf->value.i),
                type_size(tp) == 4);
        if (braced)
            needpunc(end);
        return;
    }

    sd_at = off;
    if (type_size(tp) > 0)
        sd_need(off + type_size(tp));
    switch (tp->type) {
    case bt_char:
    case bt_uchar:
        initchar();
        break;
    case bt_bool:
        initbool();
        break;
    case bt_short:
    case bt_ushort:
        initshort();
        break;
    case bt_enum:
        /* Same width as int (type_size / F.3.9); not a 16-bit short. */
    case bt_long:
    case bt_unsigned:
        initlong();
        break;
    case bt_float:
        initsingle();
        break;
    case bt_double:
        initdouble();
        break;
    case bt_pointer:
        initpointer();
        break;
    case bt_longlong:
    case bt_ulonglong:
        initlonglong();
        break;
    case bt_struct:
        if (IS_CPLX(tp)) {
            initcomplex(tp);
            break;
        }
        /* fall through */
    default:
        error(ERR_NOINIT, NULL);
        init_skip();
    }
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
    struct sdata    img;

    if (has_init) {
        getsym();
        static_image(&(sp->tp), &img);  /* all of it, before any output */
    }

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
    else
        sd_flush(&img);
    nl();
    if (has_init && !init_on)
        lits_flush();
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
 * already in use.
 */
struct auto_tgt {
    struct enode   *ep;
    struct auto_tgt *next;
};
static struct auto_tgt *auto_tgts = NULL;
static int      auto_track = 0;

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
        /* a struct expression is its address (see doinitauto) */
        if ((tp_rhs->type == bt_struct || tp_rhs->type == bt_union)
            && ep_rhs->nodetype != en_m_ref)
            tp_rhs = deref(&ep_rhs, tp_rhs);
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
    if (msp->tp->type == bt_bool)
        tp_rhs = asforcefit(NULL, msp->tp, &ep_rhs, tp_rhs);
    else if (tp_rhs->type == bt_longlong || tp_rhs->type == bt_ulonglong) {
        ep_rhs = makenode(en_llcl, ep_rhs, NULL);
        tp_rhs = &stdint;
    }
    (void) forcefit(NULL, &stdint, &ep_rhs, tp_rhs);
    snp->exp = bf_assign(ep1, ep_rhs);
    snp->next = NULL;
    addauto(snp);
}

static int      auto_read_string();
static void     auto_emit_string();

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

/*
 * char a[N] = "str" or {"str"} in a function.  An unsized array takes the
 * string's size: sp moves down by the frame bytes returned.
 */
extern int      lc_complit;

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
        if (lc_complit > (int) -sp->value.i)
            extra += lc_complit + (int) sp->value.i;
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
    init_on = 1;
    init_auto = 1;
    init_full = 1;
    init_count = 0;
    comma_held = 0;
    held_tp = NULL;
    init_braced((long) sp->value.i, sp->tp, open);
    full = init_full;
    init_on = init_auto = 0;
    auto_obj_set = 0;
    if (unsized) {
        /*
         * Size the array from its list, move it below the frame bytes in
         * use (the caller adds the returned bytes to the frame), and
         * clear it first when an element was left partly unset.
         */
        auto_track = 0;
        elsz = (long) type_size(sp->tp->btp);
        size = init_count * elsz;
        extra = (size + 1) & ~1L;
        /* and below compound literals placed while the list was read */
        if ((long) lc_complit > -sp->value.i)
            extra += (long) lc_complit + sp->value.i;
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
 * C99 compound literal (T){ ... }.
 *
 * Inside a function: an unnamed auto object, set up by the same code as a
 * local's brace initializer.  The initializing statements become comma
 * operands ahead of the object, so they run where the literal is
 * evaluated.  At file scope, or in the initializer of a static object: an
 * unnamed static object.
 *
 * lastst is '{'.  Returns the object as nameref would: the address for an
 * aggregate or array, an lvalue for a scalar.  *tpp gets its size if it
 * is an array of unknown size.
 */
extern int      in_function;
extern int      lc_auto;
int             lc_complit = 0;     /* frame bytes in use by literals */

struct enode   *
compound_literal(tpp)
    TYP           **tpp;
{
    SYM             tmp;
    struct snode   *ahead, *atail, *s;
    struct enode   *ep, *ep2, *res, **list;
    TYP            *tp, *tp2;
    long            size;
    int             al, braced, base, extra, n;
    struct slitobj *lp;
    /* the initializer this literal is part of */
    int             o_on, o_auto, o_full, o_comma, o_track, o_set;
    long            o_count, o_base;
    struct auto_tgt *o_tgts;

    tp = *tpp;
    if (!in_function || (init_on && !init_auto)) {
        lp = (struct slitobj *) xalloc(sizeof(struct slitobj));
        lp->lab = nextlabel++;
        static_image(&tp, &(lp->img));
        *tpp = tp;
        lp->tp = tp;
        lp->next = lits;
        lits = lp;
        if (OPT_REF(OPT_OFF_DataNear))
            near_label(lp->lab);
        if (!init_on)
            lits_flush();
        res = makenode(en_labcon, lp->lab, NULL);
        res->constflag = 1;
        if (tp->val_flag == 0)
            (void) deref(&res, tp);
        return res;
    }

    size = (long) type_size(tp);
    if (size <= 0 && !IS_ARRAY(tp)) {
        error(ERR_SYNTAX, "compound literal of unknown size");
        return NULL;
    }
    al = alignment(tp);
    if (al < 2 && size != 1)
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

    memset((char *) &tmp, 0, sizeof(tmp));
    tmp.name = "";
    tmp.tp = tp;
    tmp.storage_class = sc_auto;
    tmp.value.i = -(long) base;

    ahead = autohead;
    atail = autotail;
    autohead = autotail = NULL;
    o_on = init_on;
    o_auto = init_auto;
    o_full = init_full;
    o_comma = comma_held;
    o_count = init_count;
    o_track = auto_track;
    o_tgts = auto_tgts;
    o_set = auto_obj_set;
    o_base = auto_obj_base;
    auto_track = 0;
    auto_obj_set = 0;

    if (tp->type == bt_struct || tp->type == bt_union || IS_ARRAY(tp)) {
        extra = 0;
        if (is_char_array(tp)) {
            getsym();
            if (lastst == sconst)
                extra = auto_init_string(&tmp, 1);
            else
                extra = auto_init_brace(&tmp, 1);
        } else
            extra = auto_init_brace(&tmp, 0);
        tp = tmp.tp;            /* sized by the list */
        *tpp = tp;
        if (extra > 0)
            lc_complit = -(int) tmp.value.i;
        res = makenode(en_autocon, tmp.value.i, NULL);
    } else {
        /* (int){ 5 }: one expression, braces optional per 3.5.7 */
        init_on = 0;
        braced = (lastst == begin);
        if (braced)
            getsym();
        ep = makenode(en_autocon, tmp.value.i, NULL);
        (void) deref(&ep, tp);
        tp2 = exprnc(&ep2);
        if (tp2 != NULL) {
            s = (struct snode *) xalloc(sizeof(struct snode));
            memset((char *) s, 0, sizeof(struct snode));
            s->stype = st_expr;
            (void) asforcefit(&ep, tp, &ep2, tp2);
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
    if (lc_complit > lc2_auto)
        lc2_auto = lc_complit;

    /* (init1, (init2, ... object)) */
    n = 0;
    for (s = autohead; s != NULL; s = s->next)
        n++;
    if (n > 0) {
        list = (struct enode **) xalloc(n * (int) sizeof(struct enode *));
        n = 0;
        for (s = autohead; s != NULL; s = s->next)
            if (s->stype == st_expr && s->exp != NULL)
                list[n++] = s->exp;
        while (n > 0)
            res = makenode(en_void, list[--n], res);
    }
    autohead = ahead;
    autotail = atail;
    init_on = o_on;
    init_auto = o_auto;
    init_full = o_full;
    comma_held = o_comma;
    init_count = o_count;
    auto_track = o_track;
    auto_tgts = o_tgts;
    auto_obj_set = o_set;
    auto_obj_base = o_base;
    return res;
}
