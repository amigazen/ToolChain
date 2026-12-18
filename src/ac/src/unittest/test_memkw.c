/*
 * SAS/C memory and calling keywords, as NDK clib/compiler-specific.h
 * maps __CHIP__ / __FAST__ / __FAR__ / __INTERRUPT__ to them, and the
 * GCC __attribute__((chip)) spelling.  check-memkw greps the assembly.
 */
typedef unsigned short UWORD;

UWORD __chip mk_chip[2] = {1, 2};
UWORD mk_plain[2] = {3, 4};             /* not chip: __chip must not stick */
UWORD __attribute__((chip)) mk_attr[1] = {5};
UWORD __fast mk_fast[1] = {6};
long __far mk_far = 7;
UWORD __chip mk_chipbss[4];

struct MkImg { short w; };
struct MkImg __chip mk_img = {8};
struct MkImg mk_img2 = {9};             /* not chip */

long
mk_use(void)
{
    return mk_chip[0] + mk_plain[0] + mk_attr[0] + mk_fast[0] + mk_far
        + mk_chipbss[0] + mk_img.w + mk_img2.w;
}

long __interrupt
mk_server(long *p)
{
    return *p;
}
