/*
 * Fields read again and again, which Flow.c keeps in a spare register
 * (fl_keep), and addresses worked out twice (flow_same): everything here
 * changes the field in some other way in between.  Each test computes its
 * answer again through locals and returns 0 when both agree.  The functions
 * under test are called through pointers, so that they are not inlined and
 * two pointers to one object stay two registers.
 */

struct win {
    unsigned long   start, hash, mask, shift, left, prev;
    unsigned char  *text;
    unsigned short *head, *chain;
    long            count;
};

struct odd6 {
    short           a;
    long            b;
};

/*
 * A loop at the end of a function: its variables' registers are saved on
 * entry and free until then, so there is one to keep a field in.
 */
#define SPARE(n) { long e, f, g, h; \
    for (e = f = g = 0, h = (n); h > 0; h--) \
        { e += f + 1; f ^= g + h; g += e; } \
    kspare += e + f + g; }

static long     kspare;
static unsigned char kt[300];
static unsigned short kh[64], kc[64], rh[64], rc[64];
static struct win kw;

static void
setup(w, x, y)
    struct win     *w;
    unsigned long   x, y;
{
    int             i;

    for (i = 0; i < 300; i++)
        kt[i] = (unsigned char) ((x >> (i & 15)) + i * (y & 7));
    for (i = 0; i < 64; i++) {
        kh[i] = rh[i] = (unsigned short) (x + i * 77);
        kc[i] = rc[i] = (unsigned short) (y ^ i * 51);
    }
    w->start = x & 31;
    w->hash = y & 63;
    w->mask = 63;
    w->shift = 2;
    w->left = 8 + (y & 15);
    w->prev = 3 + (x & 127);
    w->text = kt;
    w->head = kh;
    w->chain = kc;
    w->count = 0;
}

/* zlib's INSERT_STRING loop */
static void
insert(s, lim)
    register struct win *s;
    unsigned long   lim;
{
    unsigned        h;

    do {
        if (++s->start <= lim) {
            s->hash = ((s->hash << s->shift) ^ s->text[s->start + 2])
                & s->mask;
            h = s->chain[s->start & s->mask] = s->head[s->hash];
            s->head[s->hash] = (unsigned short) s->start;
        }
    } while (--s->prev != 0);
}

static void     (*do_insert)() = insert;

long
t_k_insert(x, y)
    long            x, y;
{
    unsigned long   st, h, n, lim;
    int             i;

    setup(&kw, (unsigned long) x, (unsigned long) y);
    st = kw.start;
    h = kw.hash;
    n = kw.prev;
    lim = st + (y & 255) / 2;
    (*do_insert)(&kw, lim);
    do {
        ++st;
        if (st <= lim) {
            h = ((h << 2) ^ kt[st + 2]) & 63;
            rc[st & 63] = rh[h];
            rh[h] = (unsigned short) st;
        }
    } while (--n != 0);
    if (kw.start != st || kw.hash != h || kw.prev != 0)
        return 1;
    for (i = 0; i < 64; i++)
        if (rh[i] != kh[i] || rc[i] != kc[i])
            return 2;
    return 0;
}

/* a long written through another pointer that may be the same field */
static long
alias_long(s, p, v)
    struct win     *s;
    unsigned long  *p;
    unsigned long   v;
{
    unsigned long   r;

    r = s->start + v;
    *p = r * 3;
    r += s->start;
    p[1] += s->start;
    r ^= s->hash + s->start;
    r += s->hash;
    SPARE(2)
    return (long) r;
}

static long     (*do_alias_long)() = alias_long;

long
t_k_long(x, y)
    long            x, y;
{
    unsigned long   st, h, r, v;

    setup(&kw, (unsigned long) x, (unsigned long) y);
    st = kw.start;
    h = kw.hash;
    v = (unsigned long) y;
    r = st + v;
    st = r * 3;
    r += st;
    h += st;
    r ^= h + st;
    r += h;
    return (unsigned long) (*do_alias_long)(&kw, &kw.start, v) != r
        || kw.start != st || kw.hash != h;
}

/* a byte may change anything */
static long
alias_byte(s, p, v)
    struct win     *s;
    unsigned char  *p;
    int             v;
{
    long            r;

    r = s->count + s->start;
    p[3] = (unsigned char) v;
    r += s->count + s->start;
    p[0] ^= 0x40;
    r += s->count + s->start * 2;
    SPARE(2)
    return r;
}

static long     (*do_alias_byte)() = alias_byte;

long
t_k_byte(x, y)
    long            x, y;
{
    unsigned long   st, r;

    setup(&kw, (unsigned long) x, (unsigned long) y);
    st = kw.start;
    r = st;
    st = (st & 0xFFFFFF00UL) | (y & 255);
    r += st;
    st ^= 0x40000000UL;
    r += st * 2;
    return (unsigned long) (*do_alias_byte)(&kw, (unsigned char *) &kw.start,
                                      (int) y) != r;
}

/* a struct copied over the field: its last word is half of a long */
static long
alias_struct(s, d)
    struct odd6    *s, *d;
{
    long            r;

    r = s->b + s->a;
    *d = d[1];
    r += s->b * 2 + s->a;
    d[0] = d[2];
    r += s->b * 4 + s->b;
    SPARE(2)
    return r;
}

static long     (*do_alias_struct)() = alias_struct;

long
t_k_struct(x, y)
    long            x, y;
{
    struct odd6     v[3];

    v[0].a = 5;
    v[0].b = x;
    v[1].a = 7;
    v[1].b = y;
    v[2].a = 9;
    v[2].b = x ^ y;
    return (*do_alias_struct)(v, v)
        != (long) ((unsigned long) x + 5 + (unsigned long) y * 2 + 7
                   + (unsigned long) (x ^ y) * 5);
}

/* the field's own halves, and words beside it, through the same pointer */
static long
halves(p, v)
    struct odd6    *p;
    int             v;
{
    long            r;

    r = p->b;
    p->a = (short) v;
    r += p->b;
    ((short *) p)[2] = (short) v;
    r += p->b;
    ((short *) p)[1] = (short) (v + 1);
    r += p->b + p->a;
    SPARE(2)
    return r;
}

static long     (*do_halves)() = halves;

long
t_k_halves(x, y)
    long            x, y;
{
    struct odd6     o;
    unsigned long   r, b;
    short           v;

    v = (short) y;
    o.b = x;
    r = (unsigned long) x * 2;
    b = ((unsigned long) x & 0xFFFF0000UL) | ((unsigned long) y & 0xFFFFUL);
    r += b;
    b = (b & 0xFFFFUL) | (((unsigned long) (y + 1) & 0xFFFFUL) << 16);
    r += b + (unsigned long) (long) v;
    return (unsigned long) (*do_halves)(&o, (int) v) != r;
}

/* changes in place between the reads, and flags wanted after them */
static long
steps(s, k)
    register struct win *s;
    unsigned long   k;
{
    long            r;

    r = 0;
    s->start += k;
    if (s->start > 100)
        r += 1;
    s->start -= 7;
    if (s->start & 1)
        r += 2;
    s->start ^= k;
    if ((long) (s->start -= 20) < 0)
        r += 4;
    if (s->start == k)
        r += 8;
    s->start |= 256;
    if (--s->left == 0)
        r += 16;
    if ((s->count += (long) s->start) != 0)
        r += 32;
    s->start = s->left;
    return r + (long) (s->start * 64 + s->left + s->count);
}

static long     (*do_steps)() = steps;

long
t_k_steps(x, y)
    long            x, y;
{
    unsigned long   st, l, k, r;

    setup(&kw, (unsigned long) x, (unsigned long) y);
    st = kw.start;
    l = kw.left = (unsigned long) (y & 3) + 1;
    k = (unsigned long) (x >> 3) & 255;
    st += k;
    r = st > 100;
    st -= 7;
    r += (st & 1) * 2;
    st ^= k;
    st -= 20;
    if (st & 0x80000000UL)
        r += 4;
    if (st == k)
        r += 8;
    st |= 256;
    l--;
    if (l == 0)
        r += 16;
    if (st != 0)
        r += 32;
    r += l * 64 + l + st;
    return (unsigned long) (*do_steps)(&kw, k) != r || kw.start != l
        || kw.count != (long) st;
}

/* the pointer itself moves on, and more fields than there are registers */
static long
moves(p, n)
    struct win     *p;
    int             n;
{
    long            r;

    r = p->start + p->hash * p->start + p->left * p->hash + p->prev * p->left
        + p->mask * p->prev + p->shift * p->mask + p->shift + p->start;
    while (n-- > 0) {
        r += p->start - p->count;
        p++;
        r ^= p->start - p->count;
        r += p->start;
    }
    return r;
}

static long     (*do_moves)() = moves;

long
t_k_moves(x, y)
    long            x, y;
{
    static struct win w[4];
    unsigned long   st[4], r;
    int             i;

    for (i = 0; i < 4; i++) {
        setup(&w[i], (unsigned long) (x + i * 5), (unsigned long) y);
        w[i].count = y >> i;
        st[i] = w[i].start;
    }
    r = st[0] + w[0].hash * st[0] + w[0].left * w[0].hash
        + w[0].prev * w[0].left + 63 * w[0].prev + 2 * 63 + 2 + st[0];
    for (i = 0; i < 3; i++) {
        r += st[i] - (unsigned long) (y >> i);
        r ^= st[i + 1] - (unsigned long) (y >> (i + 1));
        r += st[i + 1];
    }
    return (unsigned long) (*do_moves)(w, 3) != r;
}
