/*
 * Live D0/D1 across .ldivs / .lmuls.  Same shape as bd_render in
 * ac_tests: horizon = h*3/5, step = w/10, then x/step and
 * y*255/horizon.
 *
 * temp_data() after jsr used to push a live D0 on top of the helper
 * result.  The pop then read the spill and addq dropped the quotient.
 * A buried 0 became horizon or w/10; the next x/step trapped
 * (divide-by-zero after algo/sky_r/5).
 *
 * POSIX proof: compile this file and run check_lmath_helper.py on the
 * .s.  Every jsr .l* must pop TOS into a frame slot, never
 * move.l Dn,-(A7).
 */

int
live_div_setup(w, h)
    int             w;
    int             h;
{
    int             horizon;
    int             sun_x;
    int             step;
    int             amp;
    int             x;
    int             y;
    int             t;
    int             i;
    int             f;
    int             n;

    horizon = h * 3 / 5;
    sun_x = w * 7 / 10;
    step = w / 10;
    amp = h / 5;
    n = 0;
    y = 0;
    while (y < h) {
        x = 0;
        while (x < w) {
            if (y < horizon) {
                t = y * 255 / horizon;
                n = n + 40 + t * 200 / 255;
            }
            i = x / step;
            f = x % step;
            n = n + i + f * amp / 255 + sun_x;
            x = x + 1;
        }
        y = y + 1;
    }
    return n;
}

int
main()
{
    int             v;

    v = live_div_setup(32, 24);
    if (v == 0)
        return 1;
    return 0;
}
