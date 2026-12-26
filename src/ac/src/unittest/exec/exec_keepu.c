/*
 * A union with a long and shorts: storing a short through an index changes
 * the long, so Flow.c must not keep it (the union_seen half of
 * exec_keep.c, which must have no such union in the file).
 */

union parts {
    unsigned long   l;
    unsigned short  w[2];
};

static unsigned long
mix(u, i, v)
    union parts    *u;
    int             i;
    unsigned        v;
{
    unsigned long   r;

    r = u->l;
    u->w[i] = (unsigned short) v;
    r += u->l * 3;
    u->w[i ^ 1] = (unsigned short) (v >> 3);
    return r ^ u->l;
}

long
t_k_union(x, y)
    long            x, y;
{
    union parts     u;
    unsigned long   r, l, v, hi, lo;

    v = (unsigned long) y & 0xFFFFUL;
    l = (unsigned long) x;
    u.l = l;
    r = l;
    if (x & 1) {
        l = (l & 0xFFFF0000UL) | v;
        r += l * 3;
        l = (l & 0xFFFFUL) | ((v >> 3) << 16);
    }
    else {
        l = (l & 0xFFFFUL) | (v << 16);
        r += l * 3;
        l = (l & 0xFFFF0000UL) | (v >> 3);
    }
    r ^= l;
    hi = lo = 0;
    return mix(&u, (int) (x & 1), (unsigned) v) != r || u.l != l || hi != lo;
}
