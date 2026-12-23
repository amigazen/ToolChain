/* double arithmetic with 64-bit operands and limits: FFmpeg demux.c */
#include <stdio.h>
#define I64MAX 0x7fffffffffffffffLL
struct c { long long start, duration, bit_rate; void *pb; };
static long long size(void *p) { return p ? *(long long *)p : -1; }
static void timings(struct c *ic, long long d)
{
    long long filesize;
    if (d > 0 && ic->duration == -I64MAX - 1)
        ic->duration = d;
    if (ic->pb && (filesize = size(ic->pb)) > 0 && ic->duration > 0) {
        double bitrate = (double) filesize * 8.0 * 1000000 /
                         (double) ic->duration;
        if (bitrate >= 0 && bitrate <= I64MAX)
            ic->bit_rate = bitrate;
    }
}
int main(void)
{
    static long long sz[] = { 88244, 15880, 7, 5000000000LL, 0 }, du[] = { 1000000, 40000, 3, 9000000000LL, 5 };
    int i;
    for (i = 0; i < 5; i++) {
        struct c c = { 0, -I64MAX - 1, 0, 0 };
        c.pb = &sz[i];
        timings(&c, du[i]);
        printf("%lld %lld\n", c.duration, c.bit_rate);
    }
    return 0;
}
