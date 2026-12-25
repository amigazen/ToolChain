/*
 * Frame space is shared: sibling blocks reuse it, and the struct-result
 * temporary of each call is given back after its statement.  Each
 * function needs one 16-byte slot: link A5,#-16.
 */
typedef struct { long a, b, c, d; } V;
V mk(long x);
void use(V v);
void usep(V *v);

void share_blocks(void) { { V a; usep(&a); } { V b; usep(&b); } }

void share_sret(void)
{
    use(mk(1)); use(mk(2)); use(mk(3)); use(mk(4));
}

void share_switch(int op)
{
    switch (op) {
    case 1: { V a; usep(&a); } break;
    case 2: { V b; usep(&b); } break;
    case 3: { V c; usep(&c); } break;
    }
}
