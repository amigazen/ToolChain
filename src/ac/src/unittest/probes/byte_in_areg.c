/* a byte variable was given A6 (move.b D0,A6): FFmpeg transform.c */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#define INTERPOLATE_METHOD(name) \
    static uint8_t name(float x, float y, const uint8_t *src, \
                        int width, int height, int stride, uint8_t def)
#define PIXEL(img, x, y, w, h, stride, def) \
    ((x) < 0 || (y) < 0) ? (def) : \
    (((x) >= (w) || (y) >= (h)) ? (def) : \
    img[(x) + (y) * (stride)])
INTERPOLATE_METHOD(interpolate_biquadratic)
{
    int     x_c, x_f, y_c, y_f;
    uint8_t v1,  v2,  v3,  v4;
    float   f1,  f2,  f3,  f4;

    if (x < - 1 || x > width || y < -1 || y > height)
        return def;
    else {
        x_f = (int)x;
        x_c = x_f + 1;
        y_f = (int)y;
        y_c = y_f + 1;

        v1 = PIXEL(src, x_c, y_c, width, height, stride, def);
        v2 = PIXEL(src, x_c, y_f, width, height, stride, def);
        v3 = PIXEL(src, x_f, y_c, width, height, stride, def);
        v4 = PIXEL(src, x_f, y_f, width, height, stride, def);

        f1 = 1 - sqrt((x_c - x) * (y_c - y));
        f2 = 1 - sqrt((x_c - x) * (y - y_f));
        f3 = 1 - sqrt((x - x_f) * (y_c - y));
        f4 = 1 - sqrt((x - x_f) * (y - y_f));
        return (v1 * f1 + v2 * f2 + v3 * f3 + v4 * f4) / (f1 + f2 + f3 + f4);
    }
}
unsigned char im[64];
int main(void)
{
    int i, j;
    unsigned char (*fn)(float, float, const unsigned char *, int, int, int, unsigned char) = interpolate_biquadratic;
    for (i = 0; i < 64; i++) im[i] = i * 37 + 100;
    for (i = 0; i < 40; i += 3) {
        for (j = 0; j < 40; j += 4)
            printf("%d ", fn(i / 4.0f, j / 4.0f, im, 8, 8, 8, 200));
        printf("\n");
    }
    return 0;
}
