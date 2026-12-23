/* a byte-valued ?: in int variables, many float terms: FFmpeg transform.c */
static unsigned char bil(float x, float y, const unsigned char *src, int width, int height, int stride, unsigned char def)
{
    int x_c, x_f, y_c, y_f, v1, v2, v3, v4;
#define P(img,x,y,w,h,s,d) ((x) < 0 || (y) < 0) ? (d) : (((x) >= (w) || (y) >= (h)) ? (d) : img[(x) + (y) * (s)])
    if (x < -1 || x > width || y < -1 || y > height) return def;
    x_f = (int)x; x_c = x_f + 1; y_f = (int)y; y_c = y_f + 1;
    v1 = P(src, x_c, y_c, width, height, stride, def);
    v2 = P(src, x_c, y_f, width, height, stride, def);
    v3 = P(src, x_f, y_c, width, height, stride, def);
    v4 = P(src, x_f, y_f, width, height, stride, def);
    return (v1*(x - x_f)*(y - y_f) + v2*((x - x_f)*(y_c - y)) + v3*(x_c - x)*(y - y_f) + v4*((x_c - x)*(y_c - y)));
}
#include <stdio.h>
unsigned char im[64];
int main(void) { int i, j; for (i = 0; i < 64; i++) im[i] = i * 37 + 100;
 for (i = -5; i < 40; i += 3) { for (j = -5; j < 40; j += 4) printf("%d ", bil(i < 0 || j < 0 ? -2.0f : i / 4.0f, j / 4.0f, im, 8, 8, 8, 200)); printf("\n"); }
 return 0; }
