/* stack depth followed through jump tables, shared tails and big frames */
#include <stdio.h>
#include <string.h>
static int log_it(const char *f, int a, int b) { return (int)strlen(f) + a * 3 + b; }
static int big(int n)
{
    char a[40000]; int x[4]; char b[100]; int i;
    for (i = 0; i < 4; i++) x[i] = n + i;
    memset(a, n, sizeof a); memset(b, 1, sizeof b); b[99] = 0;
    return a[39999] + a[0] + x[3] + b[99] + log_it(b + 98, x[0], a[20000]);
}
static int decode(const int *s, int n)
{
    int i, r = 0, left = n, k = 0;
    if (n < 2) { r = log_it("too small", n, 1); return r; }
    for (i = 0; left > 0; i++, left--) {
        int c = s[i % 8];
        if (c > 200) { r += log_it("bad code", c, i); return -r; }
        switch (c & 0xf0) {
        case 0x00: case 0x10: r += (c & 0x10) ? c & 15 : 1; break;
        case 0x20: case 0x30: if (!r) return log_it("no block", i, 0); r ^= i; break;
        case 0x40: case 0x50: if (r > 5000) goto out; r += c; break;
        case 0x60: do { r += 2; } while (++k & 3); break;
        case 0x70: case 0x80: r -= log_it("seven", c, r & 7); break;
        case 0xf0: return 0;
        default: r++; break;
        }
    }
out:
    return r + k;
}
int main(void)
{
    static const int s[4][8] = { { 1, 18, 33, 70, 100, 112, 129, 144 }, { 33 }, { 5, 201 }, { 80, 96, 55, 17, 23, 160, 176, 192 } };
    int i, j;
    for (i = 0; i < 4; i++) { for (j = 0; j < 20; j += 3) printf("%d ", decode(s[i], j)); printf("\n"); }
    printf("%d %d\n", big(3), big(-5));
    return 0;
}
