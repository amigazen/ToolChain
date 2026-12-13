/*
 * POSIX <sys/types.h> names as type keywords (same as int32_t).
 * lha.h uses off_t as a struct field; sys/types.h also typedefs it.
 */

typedef long off_t;

struct interfacing {
    off_t original;
    off_t packed;
    off_t read_size;
};

static off_t origsize;
static ssize_t nread;
static mode_t perms;
static time_t when;
static size_t nbytes;

int
main(void)
{
    struct interfacing iface;
    off_t x;

    iface.original = 1;
    iface.packed = 2;
    iface.read_size = 3;
    origsize = iface.original;
    nread = (ssize_t)iface.packed;
    perms = (mode_t)6;
    when = (time_t)0;
    nbytes = (size_t)(256UL * 1024);
    x = origsize + (off_t)nread + (off_t)perms + (off_t)when;
    return (int)(x - 9) + (nbytes == (size_t)262144 ? 0 : 1);
}
