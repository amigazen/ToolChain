/*
 * m68krun - load Amiga hunk object files and call functions in them on
 * the Musashi 680x0 emulator.  Host-side test and cycle-count harness
 * for AC: compile with AC, assemble with A68k, run here.
 *
 * Usage:  m68krun [-c 68000|68010|68020|68030|68040] [-a4] [-t cycles] [-T] file.o ...
 *   -T: keep the last 256 control transfers (stderr) after an exception.
 *
 * The objects are linked in memory (HUNK_CODE/DATA/BSS, RELOC32 and
 * HUNK_EXT definitions/references).  Commands are then read from stdin,
 * one per line, and each answers with one line:
 *
 *   call SYM [ARG ...]   push 32-bit ARGs C-style (last first), jsr SYM
 *       -> ok d0=XXXXXXXX d1=XXXXXXXX cycles=N regs=ok|CLOBBERED sp=ok|BAD
 *          (regs: D2-D7/A2-A6 must survive, AC's callee-saved set)
 *       -> exception N pc=XXXXXXXX cycles=N   |   timeout cycles=N
 *   addr SYM             -> addr XXXXXXXX
 *   peek SYM|ADDR N      -> peek HEX...
 *   poke SYM|ADDR HEX... -> ok
 *   quit
 *
 * ARG, ADDR: decimal, 0x hex, or @SYM for a symbol's address.
 * Cycles count from the first instruction of SYM to its final rts,
 * inclusive.
 *
 * No AmigaOS: library calls through A6 are not emulated.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "m68k.h"

#define MEM_SIZE        0x01000000UL
#define RET_SENTINEL    0x00000400UL
#define EXC_BASE        0x00000500UL    /* one word per vector */
#define LOAD_BASE       0x00001000UL
#define STACK_TOP       0x00F00000UL
#define CYCLE_LIMIT     200000000L
static long cycle_limit = CYCLE_LIMIT;     /* -t N */

#define HUNK_UNIT       0x3E7
#define HUNK_NAME       0x3E8
#define HUNK_CODE       0x3E9
#define HUNK_DATA       0x3EA
#define HUNK_BSS        0x3EB
#define HUNK_RELOC32    0x3EC
#define HUNK_RELOC16    0x3ED
#define HUNK_RELOC8     0x3EE
#define HUNK_EXT        0x3EF
#define HUNK_SYMBOL     0x3F0
#define HUNK_DEBUG      0x3F1
#define HUNK_END        0x3F2
#define HUNK_HEADER     0x3F3
#define HUNK_DREL32     0x3F7

#define EXT_DEF         1
#define EXT_ABS         2
#define EXT_RES         3
#define EXT_REF32       129
#define EXT_COMMON      130
#define EXT_REF16       131
#define EXT_REF8        132
#define EXT_DEXT16      134

static unsigned char *mem;
static unsigned long load_ptr = LOAD_BASE;

#define MAX_HUNKS 1024
static unsigned long hunk_base[MAX_HUNKS];
static unsigned long hunk_size[MAX_HUNKS];
static int nhunks;

struct sym {
    char           *name;
    unsigned long   value;
    struct sym     *next;
};
static struct sym *symtab;
static struct sym *sym_for(unsigned long pc);

struct ref {
    char           *name;
    int             type;
    unsigned long   loc;        /* absolute address of the field */
    struct ref     *next;
};
static struct ref *reflist;

static int stop_reason;         /* 0 running, 1 returned, 2 exception */
static unsigned int stop_pc;

/* ------------------------------------------------------------------ */
/* Musashi memory interface (big-endian, flat)                         */

#define ADDR(a) ((a) & (MEM_SIZE - 1))

unsigned int m68k_read_memory_8(unsigned int a)
{
    return mem[ADDR(a)];
}
unsigned int m68k_read_memory_16(unsigned int a)
{
    return (mem[ADDR(a)] << 8) | mem[ADDR(a + 1)];
}
unsigned int m68k_read_memory_32(unsigned int a)
{
    return ((unsigned int) mem[ADDR(a)] << 24) | (mem[ADDR(a + 1)] << 16)
        | (mem[ADDR(a + 2)] << 8) | mem[ADDR(a + 3)];
}
unsigned int m68k_read_disassembler_8(unsigned int a)
{
    return m68k_read_memory_8(a);
}
unsigned int m68k_read_disassembler_16(unsigned int a)
{
    return m68k_read_memory_16(a);
}
unsigned int m68k_read_disassembler_32(unsigned int a)
{
    return m68k_read_memory_32(a);
}
/*
 * M68KRUN_PROFILE=1: count the cycles of every instruction; the `profile`
 * command prints the hottest functions (nearest symbol at or below)
 * and the hottest instructions.
 */
static unsigned int *prof;

struct sym;
static void profile_report(void);

/* M68KRUN_WATCH=addr (hex): report each write that touches 4 bytes there */
static unsigned long watch_addr;
static int      watch_on;
static unsigned long watch_val;     /* M68KRUN_WATCHVAL=hex: 32-bit writes of it */
static int      watchval_on;

static void watch(unsigned int a, int n, unsigned int v)
{
    if (watchval_on && n == 4 && v == watch_val)
        fprintf(stderr, "watchval pc=%08x addr=%08x\n",
                m68k_get_reg(NULL, M68K_REG_PPC), a);
    if (watch_on && ADDR(a) < watch_addr + 4 && ADDR(a) + n > watch_addr)
        fprintf(stderr, "watch pc=%08x addr=%08x size=%d val=%08x\n",
                m68k_get_reg(NULL, M68K_REG_PPC), a, n, v);
}

void m68k_write_memory_8(unsigned int a, unsigned int v)
{
    watch(a, 1, v);
    mem[ADDR(a)] = (unsigned char) v;
}
void m68k_write_memory_16(unsigned int a, unsigned int v)
{
    watch(a, 2, v);
    mem[ADDR(a)] = (unsigned char) (v >> 8);
    mem[ADDR(a + 1)] = (unsigned char) v;
}
void m68k_write_memory_32(unsigned int a, unsigned int v)
{
    watch(a, 4, v);
    mem[ADDR(a)] = (unsigned char) (v >> 24);
    mem[ADDR(a + 1)] = (unsigned char) (v >> 16);
    mem[ADDR(a + 2)] = (unsigned char) (v >> 8);
    mem[ADDR(a + 3)] = (unsigned char) v;
}

/* ------------------------------------------------------------------ */
/* Fake AmigaOS: exec OpenLibrary/CloseLibrary and the IEEE math       */
/* libraries, as jump tables whose entries trap to host C (real IEEE   */
/* doubles).  SysBase ($4) is set after reset.  Library calls scramble */
/* the scratch registers they may clobber, like the real ones, so a    */
/* caller that keeps a value in A0/A1 (or D1 after a single-result     */
/* call) is caught.                                                    */

#define LIB_EXEC        0
#define LIB_DOUBBAS     1
#define LIB_DOUBTRANS   2
#define LIB_SINGBAS     3
#define LIB_HOSTNET     4       /* test-only: TCP to 127.0.0.1 (TLS tests) */
#define NLIBS           5
#define LIB_SLOTS       100
#define FAKE_LIB(l)     (0x00F40000UL + (unsigned long) (l) * 0x1000UL)
#define TRAP_BASE       0x00F80000UL
#define TRAP(l, slot)   (TRAP_BASE + ((unsigned long) (l) * 128 + (slot)) * 2)

static const char *lib_names[NLIBS] = {
    "exec.library", "mathieeedoubbas.library",
    "mathieeedoubtrans.library", "mathieeesingbas.library",
    "m68krun-hostnet.library"
};
static long     lib_opens[NLIBS];       /* OpenLibrary successes */
static long     lib_closes[NLIBS];

static void fake_os_init(void)
{
    unsigned long   l, k, at;

    for (l = 0; l < NLIBS; l++) {
        for (k = 1; k <= LIB_SLOTS; k++) {
            at = FAKE_LIB(l) - 6 * k;
            m68k_write_memory_16(at, 0x4EF9);           /* jmp abs.l */
            m68k_write_memory_32(at + 2, TRAP(l, k));
            m68k_write_memory_16(TRAP(l, k), 0x4E75);   /* rts */
        }
    }
}

static double get_d(m68k_register_t hi, m68k_register_t lo)
{
    unsigned long long b;
    double          d;

    b = ((unsigned long long) m68k_get_reg(NULL, hi) << 32)
        | m68k_get_reg(NULL, lo);
    memcpy(&d, &b, 8);
    return d;
}

static void set_d(double d)
{
    unsigned long long b;

    memcpy(&b, &d, 8);
    m68k_set_reg(M68K_REG_D0, (unsigned int) (b >> 32));
    m68k_set_reg(M68K_REG_D1, (unsigned int) b);
}

static float get_s(m68k_register_t r)
{
    unsigned int    b;
    float           f;

    b = m68k_get_reg(NULL, r);
    memcpy(&f, &b, 4);
    return f;
}

static void set_s(float f)
{
    unsigned int    b;

    memcpy(&b, &f, 4);
    m68k_set_reg(M68K_REG_D0, b);
    m68k_set_reg(M68K_REG_D1, 0xDEADBEEF);
}

static long fix_d(double d)
{
    if (d != d)
        return 0;
    if (d >= 2147483647.0)
        return 2147483647L;
    if (d <= -2147483648.0)
        return -2147483647L - 1;
    return (long) d;            /* truncates toward zero */
}

static void set_cmp(int c)
{
    unsigned int    sr;

    m68k_set_reg(M68K_REG_D0, (unsigned int) (long) c);
    sr = m68k_get_reg(NULL, M68K_REG_SR) & ~0x1FU;
    if (c == 0)
        sr |= 4;                /* Z */
    if (c < 0)
        sr |= 8;                /* N */
    m68k_set_reg(M68K_REG_SR, sr);
}

static int cmp_d(double a, double b)
{
    return a < b ? -1 : a > b ? 1 : 0;
}

/*
 * m68krun-hostnet.library: lets a test drive a real TCP connection on the
 * host (scripts/mbedtls_tls_test.py runs an Mbed TLS client against
 * openssl s_server).  Blocking calls; results in D0.
 *   -30 connect(d0 port) -> fd       -36 send(d0 fd, a0 buf, d1 len) -> n
 *   -42 recv(d0 fd, a0 buf, d1 len)  -48 close(d0 fd)
 *   -54 time() -> Unix seconds       -60 puts(a0 string) to stderr
 */
static void hostnet_trap(unsigned long slot)
{
    struct sockaddr_in sa;
    unsigned char   buf[16384];
    unsigned long   a0, n, i;
    long            r;
    int             fd;

    fd = (int) m68k_get_reg(NULL, M68K_REG_D0);
    a0 = m68k_get_reg(NULL, M68K_REG_A0);
    n = m68k_get_reg(NULL, M68K_REG_D1);
    if (n > sizeof buf)
        n = sizeof buf;
    r = -1;
    switch (slot * 6) {
    case 30:
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd >= 0) {
            memset(&sa, 0, sizeof sa);
            sa.sin_family = AF_INET;
            sa.sin_port = htons((unsigned short) m68k_get_reg(NULL, M68K_REG_D0));
            sa.sin_addr.s_addr = htonl(0x7F000001UL);
            if (connect(fd, (struct sockaddr *) &sa, sizeof sa) == 0)
                r = fd;
            else
                close(fd);
        }
        break;
    case 36:
        for (i = 0; i < n; i++)
            buf[i] = (unsigned char) m68k_read_memory_8(a0 + i);
        r = (long) send(fd, buf, n, 0);
        break;
    case 42:
        r = (long) recv(fd, buf, n, 0);
        for (i = 0; r > 0 && i < (unsigned long) r; i++)
            m68k_write_memory_8(a0 + i, buf[i]);
        break;
    case 48:
        r = close(fd);
        break;
    case 54:
        r = (long) time(NULL);
        break;
    case 60:
        for (i = 0; i < sizeof buf - 1; i++)
            if ((buf[i] = (unsigned char) m68k_read_memory_8(a0 + i)) == 0)
                break;
        buf[i] = 0;
        fprintf(stderr, "%s", (char *) buf);
        r = 0;
        break;
    default:
        fprintf(stderr, "m68krun: hostnet LVO -%lu not faked\n", slot * 6);
        exit(2);
    }
    m68k_set_reg(M68K_REG_D0, (unsigned int) r);
}

static void lib_trap(unsigned long l, unsigned long slot)
{
    double          a, b;
    unsigned long   name, i;
    char            buf[64];
    int             dres;

    dres = 1;
    a = get_d(M68K_REG_D0, M68K_REG_D1);
    b = get_d(M68K_REG_D2, M68K_REG_D3);
    if (l == LIB_EXEC) {
        dres = 0;
        if (slot == 552 / 6) {                  /* OpenLibrary(a1, d0) */
            name = m68k_get_reg(NULL, M68K_REG_A1);
            for (i = 0; i < sizeof buf - 1; i++)
                if ((buf[i] = (char) m68k_read_memory_8(name + i)) == 0)
                    break;
            buf[i] = 0;
            m68k_set_reg(M68K_REG_D0, 0);
            for (i = 1; i < NLIBS; i++)
                if (strcmp(buf, lib_names[i]) == 0) {
                    lib_opens[i]++;
                    m68k_set_reg(M68K_REG_D0, FAKE_LIB(i));
                }
        }
        else if (slot == 414 / 6) {             /* CloseLibrary(a1) */
            for (i = 1; i < NLIBS; i++)
                if (m68k_get_reg(NULL, M68K_REG_A1) == FAKE_LIB(i))
                    lib_closes[i]++;
        }
        else {
            fprintf(stderr, "m68krun: exec LVO -%lu not faked\n", slot * 6);
            exit(2);
        }
    }
    else if (l == LIB_HOSTNET) {
        hostnet_trap(slot);
        dres = 0;
    }
    else if (l == LIB_DOUBBAS) {
        switch (slot * 6) {
        case 30: m68k_set_reg(M68K_REG_D0, (unsigned int) fix_d(a)); dres = 0; break;
        case 36: set_d((double) (long) (int) m68k_get_reg(NULL, M68K_REG_D0)); break;
        case 42: set_cmp(cmp_d(a, b)); dres = 0; break;
        case 48: set_cmp(cmp_d(a, 0.0)); dres = 0; break;
        case 54: set_d(fabs(a)); break;
        case 60: set_d(-a); break;
        case 66: set_d(a + b); break;
        case 72: set_d(a - b); break;
        case 78: set_d(a * b); break;
        case 84: set_d(a / b); break;
        case 90: set_d(floor(a)); break;
        case 96: set_d(ceil(a)); break;
        default:
            fprintf(stderr, "m68krun: doubbas LVO -%lu not faked\n", slot * 6);
            exit(2);
        }
    }
    else if (l == LIB_DOUBTRANS) {
        switch (slot * 6) {
        case 30: set_d(atan(a)); break;
        case 36: set_d(sin(a)); break;
        case 42: set_d(cos(a)); break;
        case 48: set_d(tan(a)); break;
        case 60: set_d(sinh(a)); break;
        case 66: set_d(cosh(a)); break;
        case 72: set_d(tanh(a)); break;
        case 78: set_d(exp(a)); break;
        case 84: set_d(log(a)); break;
        case 90: set_d(pow(a, b)); break;       /* D0/D1 ^ D2/D3 */
        case 96: set_d(sqrt(a)); break;
        case 114: set_d(asin(a)); break;
        case 120: set_d(acos(a)); break;
        case 126: set_d(log10(a)); break;
        default:
            fprintf(stderr, "m68krun: doubtrans LVO -%lu not faked\n", slot * 6);
            exit(2);
        }
    }
    else {
        float           x, y;

        dres = 0;
        x = get_s(M68K_REG_D0);
        y = get_s(M68K_REG_D1);
        switch (slot * 6) {
        case 30: m68k_set_reg(M68K_REG_D0, (unsigned int) fix_d(x)); break;
        case 36: set_s((float) (long) (int) m68k_get_reg(NULL, M68K_REG_D0)); break;
        case 42: set_cmp(x < y ? -1 : x > y ? 1 : 0); break;
        case 48: set_cmp(x < 0 ? -1 : x > 0 ? 1 : 0); break;
        case 54: set_s(fabsf(x)); break;
        case 60: set_s(-x); break;
        case 66: set_s(x + y); break;
        case 72: set_s(x - y); break;
        case 78: set_s(x * y); break;
        case 84: set_s(x / y); break;
        case 90: set_s(floorf(x)); break;
        case 96: set_s(ceilf(x)); break;
        default:
            fprintf(stderr, "m68krun: singbas LVO -%lu not faked\n", slot * 6);
            exit(2);
        }
    }
    /* scratch registers a real library may leave changed */
    m68k_set_reg(M68K_REG_A0, 0xBAD0A000);
    m68k_set_reg(M68K_REG_A1, 0xBAD0A001);
    if (!dres && !(l == LIB_EXEC))
        ;
    (void) dres;
}

/*
 * -T: the last control transfers (a PC that does not follow on from the
 * one before), printed with an exception: the path to a wild jump.
 */
#define PC_RING 256
static int pc_trace;
static unsigned long pc_ring[PC_RING];
static unsigned pc_ring_n;
static unsigned long pc_last;

void m68krun_instr_hook(unsigned int pc)
{
    if (pc_trace) {
        if (pc < pc_last || pc > pc_last + 10)
            pc_ring[pc_ring_n++ % PC_RING] = pc;
        pc_last = pc;
    }
    if (pc >= TRAP_BASE && pc < TRAP(NLIBS, 0)) {
        lib_trap((pc - TRAP_BASE) / 2 / 128, (pc - TRAP_BASE) / 2 % 128);
        return;                 /* then the rts there returns */
    }
    if (pc == RET_SENTINEL) {
        stop_reason = 1;
        stop_pc = pc;
        m68k_end_timeslice();
    }
    else if (pc >= EXC_BASE && pc < EXC_BASE + 2 * 256) {
        stop_reason = 2;
        stop_pc = pc;
        m68k_end_timeslice();
    }
}

/* ------------------------------------------------------------------ */
/* Hunk object loader                                                  */

static FILE    *objf;
static const char *objname;

static void die(const char *msg)
{
    fprintf(stderr, "m68krun: %s: %s\n", objname ? objname : "", msg);
    exit(2);
}

static int get32(unsigned long *v)
{
    unsigned char b[4];

    if (fread(b, 1, 4, objf) != 4)
        return 0;
    *v = ((unsigned long) b[0] << 24) | ((unsigned long) b[1] << 16)
        | ((unsigned long) b[2] << 8) | b[3];
    return 1;
}

static unsigned long need32(void)
{
    unsigned long   v;

    if (!get32(&v))
        die("truncated object");
    return v;
}

static void skip_longs(unsigned long n)
{
    while (n--)
        need32();
}

static char *get_name(unsigned long nlongs)
{
    char           *s;
    unsigned long   i;

    s = (char *) malloc(nlongs * 4 + 1);
    if (s == NULL)
        die("out of memory");
    if (nlongs && fread(s, 1, nlongs * 4, objf) != nlongs * 4)
        die("truncated name");
    s[nlongs * 4] = '\0';
    for (i = 0; i < nlongs * 4; i++)    /* names are NUL padded */
        if (s[i] == '\0')
            break;
    s[i] = '\0';
    return s;
}

static struct sym *find_sym(const char *name)
{
    struct sym     *s;

    for (s = symtab; s != NULL; s = s->next)
        if (strcmp(s->name, name) == 0)
            return s;
    return NULL;
}

static void define_sym(char *name, unsigned long value)
{
    struct sym     *s;

    if (find_sym(name) != NULL) {
        fprintf(stderr, "m68krun: duplicate symbol %s\n", name);
        exit(2);
    }
    s = (struct sym *) malloc(sizeof(struct sym));
    s->name = name;
    s->value = value;
    s->next = symtab;
    symtab = s;
}

static unsigned long hunk_alloc(unsigned long bytes)
{
    unsigned long   at;

    load_ptr = (load_ptr + 7) & ~7UL;
    at = load_ptr;
    load_ptr += bytes;
    if (load_ptr >= STACK_TOP - 0x10000)
        die("objects too large");
    return at;
}

/*
 * Relocations wait until the whole file is loaded: a hunk may refer to
 * one that comes after it (A68k numbers re-entered SECTIONs in order).
 */
struct pend {
    int             type;       /* HUNK_RELOC32 / HUNK_RELOC16 */
    int             target;     /* global hunk index */
    unsigned long   at;         /* absolute address of the field */
};
static struct pend *pend;
static unsigned long npend, cappend;

static void pend_add(int type, int target, unsigned long at)
{
    if (npend == cappend) {
        cappend = cappend ? cappend * 2 : 1024;
        pend = (struct pend *) realloc(pend, cappend * sizeof *pend);
        if (pend == NULL)
            die("out of memory");
    }
    pend[npend].type = type;
    pend[npend].target = target;
    pend[npend].at = at;
    npend++;
}

static void pend_apply(void)
{
    unsigned long   i, at;
    long            d;
    int             n;

    for (i = 0; i < npend; i++) {
        n = pend[i].target;
        at = pend[i].at;
        if (n >= nhunks)
            die("reloc to unknown hunk");
        if (pend[i].type == HUNK_RELOC32)
            m68k_write_memory_32(at, m68k_read_memory_32(at) + hunk_base[n]);
        else {
            /*
             * 16-bit PC-relative (A68k: bsr/bra/(d16,PC) into another hunk,
             * e.g. after SECTION 1,CODE is re-entered).  Blink merges the
             * same-named hunks; here they are laid out close together, so
             * patch the displacement: word += target base - field address.
             */
            d = (long) (short) m68k_read_memory_16(at)
                + (long) hunk_base[n] - (long) at;
            if (d < -32768L || d > 32767L)
                die("RELOC16 out of range");
            m68k_write_memory_16(at, (unsigned int) d & 0xFFFF);
        }
    }
    npend = 0;
}

static void load_object(const char *path)
{
    unsigned long   type, n, v, i, cnt, size, first, last;
    int             unit_first, cur, ext_type, loadfile, next_hunk;
    char           *name;

    objname = path;
    objf = fopen(path, "rb");
    if (objf == NULL)
        die("cannot open");
    unit_first = nhunks;
    cur = -1;
    loadfile = 0;
    next_hunk = 0;
    while (get32(&type)) {
        type &= 0x3FFFFFFF;
        switch (type) {
        case HUNK_HEADER:
            /*
             * Linked load file (alink/Blink output): hunks are sized up
             * front, RELOC32 targets are absolute hunk numbers, and
             * HUNK_SYMBOL (alink ADDSYM) supplies the symbols to call.
             */
            while ((n = need32()) != 0)
                skip_longs(n);  /* resident library names */
            need32();           /* table size */
            first = need32();
            last = need32();
            unit_first = nhunks - (int) first;
            next_hunk = nhunks;
            for (i = first; i <= last; i++) {
                size = need32();
                if ((size >> 30) == 3)
                    need32();
                size = (size & 0x3FFFFFFF) * 4;
                if (nhunks >= MAX_HUNKS)
                    die("too many hunks");
                hunk_size[nhunks] = size;
                hunk_base[nhunks] = hunk_alloc(size);
                nhunks++;
            }
            loadfile = 1;
            break;
        case HUNK_UNIT:
        case HUNK_NAME:
            skip_longs(need32());
            break;
        case HUNK_CODE:
        case HUNK_DATA:
        case HUNK_BSS:
            size = need32();
            if ((size >> 30) == 3)
                need32();       /* extended memory attributes */
            size = (size & 0x3FFFFFFF) * 4;
            if (loadfile) {
                if (next_hunk >= nhunks)
                    die("more hunks than the header lists");
                cur = next_hunk++;
                if (size > hunk_size[cur])
                    die("hunk larger than its header size");
            }
            else {
                if (nhunks >= MAX_HUNKS)
                    die("too many hunks");
                cur = nhunks++;
                hunk_size[cur] = size;
                hunk_base[cur] = hunk_alloc(size);
            }
            if (type != HUNK_BSS) {
                if (size && fread(mem + hunk_base[cur], 1, size, objf) != size)
                    die("truncated hunk");
            }
            break;
        case HUNK_RELOC32:
        case HUNK_DREL32:
            if (cur < 0)
                die("reloc before hunk");
            for (;;) {
                cnt = need32();
                if (cnt == 0)
                    break;
                n = need32() + unit_first;      /* target hunk in this unit */
                for (i = 0; i < cnt; i++)
                    pend_add(HUNK_RELOC32, (int) n, hunk_base[cur] + need32());
            }
            break;
        case HUNK_RELOC16:
            if (cur < 0)
                die("reloc before hunk");
            for (;;) {
                cnt = need32();
                if (cnt == 0)
                    break;
                n = need32() + unit_first;
                for (i = 0; i < cnt; i++)
                    pend_add(HUNK_RELOC16, (int) n, hunk_base[cur] + need32());
            }
            break;
        case HUNK_RELOC8:
            die("RELOC8 not supported");
            break;
        case HUNK_EXT:
            if (cur < 0)
                die("ext before hunk");
            for (;;) {
                v = need32();
                if (v == 0)
                    break;
                ext_type = (int) (v >> 24);
                name = get_name(v & 0xFFFFFF);
                switch (ext_type) {
                case EXT_DEF:
                case EXT_RES:
                    define_sym(name, hunk_base[cur] + need32());
                    break;
                case EXT_ABS:
                    define_sym(name, need32());
                    break;
                case EXT_COMMON:
                    need32();   /* common size: treat as a reference */
                    /* FALLTHROUGH */
                case EXT_REF32:
                case EXT_REF16:
                case EXT_REF8:
                case EXT_DEXT16:
                    cnt = need32();
                    for (i = 0; i < cnt; i++) {
                        struct ref     *r;

                        r = (struct ref *) malloc(sizeof(struct ref));
                        r->name = name;
                        r->type = ext_type == EXT_COMMON ? EXT_REF32 : ext_type;
                        r->loc = hunk_base[cur] + need32();
                        r->next = reflist;
                        reflist = r;
                    }
                    break;
                default:
                    fprintf(stderr, "m68krun: %s: ext type %d unsupported\n",
                            path, ext_type);
                    exit(2);
                }
            }
            break;
        case HUNK_SYMBOL:
            for (;;) {
                v = need32();
                if (v == 0)
                    break;
                if (loadfile && cur >= 0) {
                    name = get_name(v & 0xFFFFFF);
                    n = need32();
                    if (find_sym(name) == NULL)
                        define_sym(name, hunk_base[cur] + n);
                }
                else
                    skip_longs(v + 1);
            }
            break;
        case HUNK_DEBUG:
            skip_longs(need32());
            break;
        case HUNK_END:
            break;
        default:
            fprintf(stderr, "m68krun: %s: hunk type %#lx unsupported\n",
                    path, type);
            exit(2);
        }
    }
    pend_apply();
    fclose(objf);
    objname = NULL;
}

static unsigned long near_base;         /* A4 for EXT_DEXT16 */

static int resolve_refs(void)
{
    struct ref     *r;
    struct sym     *s;
    long            d;
    int             bad;

    bad = 0;
    for (r = reflist; r != NULL; r = r->next) {
        s = find_sym(r->name);
        if (s == NULL) {
            fprintf(stderr, "m68krun: undefined symbol %s\n", r->name);
            bad = 1;
            continue;
        }
        switch (r->type) {
        case EXT_REF32:
            m68k_write_memory_32(r->loc,
                m68k_read_memory_32(r->loc) + s->value);
            break;
        case EXT_REF16:
            d = (long) s->value - (long) r->loc;
            if (d < -32768 || d > 32767) {
                fprintf(stderr, "m68krun: %s out of 16-bit range\n", r->name);
                bad = 1;
            }
            m68k_write_memory_16(r->loc, (unsigned int) d & 0xFFFF);
            break;
        case EXT_REF8:
            d = (long) s->value - (long) r->loc;
            m68k_write_memory_8(r->loc, (unsigned int) d & 0xFF);
            break;
        case EXT_DEXT16:
            d = (long) s->value - (long) near_base;
            m68k_write_memory_16(r->loc, (unsigned int) d & 0xFFFF);
            break;
        }
    }
    return bad;
}

/* ------------------------------------------------------------------ */
/* Commands                                                            */

static int parse_value(const char *tok, unsigned long *out)
{
    struct sym     *s;
    char           *end;

    if (tok[0] == '@') {
        s = find_sym(tok + 1);
        if (s == NULL)
            return 0;
        *out = s->value;
        return 1;
    }
    *out = strtoul(tok, &end, 0);
    if (*end != '\0') {
        s = find_sym(tok);      /* bare symbol */
        if (s == NULL)
            return 0;
        *out = s->value;
    }
    return 1;
}

static const m68k_register_t saved_regs[] = {
    M68K_REG_D2, M68K_REG_D3, M68K_REG_D4, M68K_REG_D5, M68K_REG_D6,
    M68K_REG_D7, M68K_REG_A2, M68K_REG_A3, M68K_REG_A4, M68K_REG_A5,
    M68K_REG_A6
};
#define NSAVED (sizeof(saved_regs) / sizeof(saved_regs[0]))

static void do_call(char **tok, int ntok)
{
    struct sym     *s;
    unsigned long   args[64], sp, before[NSAVED];
    long            cycles;
    int             i, clobbered;

    s = find_sym(tok[1]);
    if (s == NULL) {
        printf("error undefined %s\n", tok[1]);
        return;
    }
    if (ntok - 2 > 64) {
        printf("error too many args\n");
        return;
    }
    for (i = 2; i < ntok; i++)
        if (!parse_value(tok[i], &args[i - 2])) {
            printf("error bad arg %s\n", tok[i]);
            return;
        }
    sp = STACK_TOP;
    for (i = ntok - 3; i >= 0; i--) {
        sp -= 4;
        m68k_write_memory_32(sp, args[i]);
    }
    sp -= 4;
    m68k_write_memory_32(sp, RET_SENTINEL);

    m68k_set_reg(M68K_REG_SR, 0x2700);
    for (i = 0; i < 8; i++)
        m68k_set_reg((m68k_register_t) (M68K_REG_D0 + i), 0xD0D0D0D0UL + i);
    for (i = 0; i < 7; i++)
        m68k_set_reg((m68k_register_t) (M68K_REG_A0 + i), 0xA0A0A0A0UL + i);
    if (near_base)
        m68k_set_reg(M68K_REG_A4, near_base);
    m68k_set_reg(M68K_REG_A7, sp);
    m68k_set_reg(M68K_REG_PC, s->value);
    for (i = 0; i < (int) NSAVED; i++)
        before[i] = m68k_get_reg(NULL, saved_regs[i]);

    stop_reason = 0;
    cycles = 0;
    while (stop_reason == 0 && cycles < cycle_limit) {
        if (prof != NULL) {
            /* exact: each instruction's cycles go to its own address */
            unsigned long   pc = ADDR(m68k_get_reg(NULL, M68K_REG_PC));
            int             c = m68k_execute(1);

            cycles += c;
            prof[pc >> 1] += (unsigned int) c;
        }
        else
            cycles += m68k_execute(1000000);
    }

    if (stop_reason == 0) {
        printf("timeout cycles=%ld\n", cycles);
        return;
    }
    if (stop_reason == 2) {
        printf("exception %u pc=%08x cycles=%ld\n",
               (unsigned) ((stop_pc - EXC_BASE) / 2),
               m68k_read_memory_32(m68k_get_reg(NULL, M68K_REG_A7) + 2),
               cycles);
        if (pc_trace) {
            unsigned        k;
            struct sym     *ps;

            for (k = pc_ring_n > PC_RING ? pc_ring_n - PC_RING : 0; k < pc_ring_n; k++) {
                unsigned long a = pc_ring[k % PC_RING];

                ps = sym_for(a);
                fprintf(stderr, "  trace %08lx %s+%lu\n", a,
                        ps ? ps->name : "?", ps ? a - ps->value : 0UL);
            }
        }
        return;
    }
    clobbered = 0;
    for (i = 0; i < (int) NSAVED; i++)
        if (m68k_get_reg(NULL, saved_regs[i]) != before[i])
            clobbered = 1;
    printf("ok d0=%08x d1=%08x cycles=%ld regs=%s sp=%s\n",
           m68k_get_reg(NULL, M68K_REG_D0), m68k_get_reg(NULL, M68K_REG_D1),
           cycles, clobbered ? "CLOBBERED" : "ok",
           m68k_get_reg(NULL, M68K_REG_A7) == sp + 4 ? "ok" : "BAD");
}

static void do_peek(char **tok, int ntok)
{
    unsigned long   a, n, i;

    if (ntok < 3 || !parse_value(tok[1], &a) || !parse_value(tok[2], &n)) {
        printf("error usage: peek ADDR N\n");
        return;
    }
    printf("peek ");
    for (i = 0; i < n; i++)
        printf("%02x", m68k_read_memory_8((unsigned int) (a + i)));
    printf("\n");
}

static void do_poke(char **tok, int ntok)
{
    unsigned long   a;
    const char     *h;
    unsigned int    byte;
    int             i;

    if (ntok < 3 || !parse_value(tok[1], &a)) {
        printf("error usage: poke ADDR HEX\n");
        return;
    }
    for (i = 2; i < ntok; i++)
        for (h = tok[i]; h[0] && h[1]; h += 2) {
            if (sscanf(h, "%2x", &byte) != 1) {
                printf("error bad hex\n");
                return;
            }
            m68k_write_memory_8((unsigned int) a++, byte);
        }
    printf("ok\n");
}

int main(int argc, char **argv)
{
    char            line[4096], *tok[80];
    int             i, ntok, cpu, use_a4;
    unsigned long   v;
    struct sym     *s;

    cpu = M68K_CPU_TYPE_68000;
    use_a4 = 0;
    mem = (unsigned char *) calloc(1, MEM_SIZE);
    if (mem == NULL)
        die("out of memory");

    if (getenv("M68KRUN_PROFILE") != NULL)
        prof = (unsigned int *) calloc(MEM_SIZE / 2, sizeof(unsigned int));
    if (getenv("M68KRUN_WATCHVAL") != NULL) {
        watch_val = strtoul(getenv("M68KRUN_WATCHVAL"), NULL, 16);
        watchval_on = 1;
    }
    if (getenv("M68KRUN_WATCH") != NULL) {
        watch_addr = strtoul(getenv("M68KRUN_WATCH"), NULL, 16);
        watch_on = 1;
    }
    for (i = 1; i < argc && argv[i][0] == '-'; i++) {
        if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            v = strtoul(argv[++i], NULL, 10);
            cpu = v == 68010 ? M68K_CPU_TYPE_68010
                : v == 68020 ? M68K_CPU_TYPE_68020
                : v == 68030 ? M68K_CPU_TYPE_68030
                : v == 68040 ? M68K_CPU_TYPE_68040
                : M68K_CPU_TYPE_68000;
        }
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
            cycle_limit = atol(argv[++i]);
        else if (strcmp(argv[i], "-T") == 0)
            pc_trace = 1;
        else if (strcmp(argv[i], "-a4") == 0)
            use_a4 = 1;
        else {
            fprintf(stderr, "usage: m68krun [-c CPU] [-a4] file.o ...\n");
            return 2;
        }
    }
    if (i >= argc) {
        fprintf(stderr, "usage: m68krun [-c CPU] [-a4] file.o ...\n");
        return 2;
    }

    /* Vectors: initial SSP/PC, then every exception to its own word. */
    m68k_write_memory_32(0, STACK_TOP);
    m68k_write_memory_32(4, RET_SENTINEL);
    for (v = 2; v < 256; v++)
        m68k_write_memory_32((unsigned int) (v * 4),
                             (unsigned int) (EXC_BASE + v * 2));
    m68k_write_memory_16(RET_SENTINEL, 0x4E71);         /* nop */
    for (v = 0; v < 256; v++)
        m68k_write_memory_16((unsigned int) (EXC_BASE + v * 2), 0x4E71);

    for (; i < argc; i++)
        load_object(argv[i]);
    if (use_a4) {
        /* SAS/C small data: A4 = __LinkerDB, near data + 0x7FFE. */
        s = find_sym("_LinkerDB");     /* linked by alink (ADDSYM) */
        if (s == NULL)
            s = find_sym("__LinkerDB");
        near_base = s != NULL ? s->value : 0x7FFE;
    }
    if (resolve_refs())
        return 1;

    m68k_init();
    m68k_set_cpu_type(cpu);
    m68k_pulse_reset();
    fake_os_init();
    m68k_write_memory_32(4, FAKE_LIB(LIB_EXEC));        /* SysBase */

    setvbuf(stdout, NULL, _IOLBF, 0);
    while (fgets(line, sizeof line, stdin) != NULL) {
        ntok = 0;
        tok[ntok] = strtok(line, " \t\r\n");
        while (tok[ntok] != NULL && ntok < 79)
            tok[++ntok] = strtok(NULL, " \t\r\n");
        if (ntok == 0)
            continue;
        if (strcmp(tok[0], "call") == 0 && ntok >= 2)
            do_call(tok, ntok);
        else if (strcmp(tok[0], "addr") == 0 && ntok == 2) {
            s = find_sym(tok[1]);
            if (s == NULL)
                printf("error undefined %s\n", tok[1]);
            else
                printf("addr %08lx\n", s->value);
        }
        else if (strcmp(tok[0], "peek") == 0)
            do_peek(tok, ntok);
        else if (strcmp(tok[0], "poke") == 0)
            do_poke(tok, ntok);
        else if (strcmp(tok[0], "libstat") == 0) {
            printf("libstat");
            for (i = 1; i < NLIBS; i++)
                printf(" %s=%ld/%ld", lib_names[i], lib_opens[i], lib_closes[i]);
            printf("\n");
        }
        else if (strcmp(tok[0], "profile") == 0)
            profile_report();
        else if (strcmp(tok[0], "quit") == 0)
            break;
        else
            printf("error unknown command %s\n", tok[0]);
    }
    return 0;
}


/* nearest symbol at or below PC */
static struct sym *sym_for(unsigned long pc)
{
    struct sym     *s, *best;

    best = NULL;
    for (s = symtab; s != NULL; s = s->next)
        if (s->value <= pc && s->name[0] != '.' && (best == NULL || s->value > best->value))
            best = s;
    for (s = symtab; s != NULL; s = s->next)
        if (s->value <= pc && s->name[0] == '.' && (best == NULL || s->value > best->value))
            best = s;
    return best;
}

static void profile_report(void)
{
    unsigned long   i, total, n;
    unsigned long   top[40], topn[40];
    int             k, j, nt;
    struct fsum { struct sym *s; unsigned long n; } f[400];
    int             nf;
    struct sym     *s;

    if (prof == NULL) {
        printf("profile off (set M68KRUN_PROFILE)\n");
        return;
    }
    total = 0;
    nf = 0;
    nt = 0;
    for (i = 0; i < MEM_SIZE / 2; i++) {
        n = prof[i];
        if (n == 0)
            continue;
        total += n;
        s = sym_for(i * 2);
        for (k = 0; k < nf; k++)
            if (f[k].s == s)
                break;
        if (k == nf && nf < 400) {
            f[nf].s = s;
            f[nf].n = 0;
            nf++;
        }
        if (k < 400)
            f[k].n += n;
        /* keep the 40 hottest PCs */
        for (k = 0; k < nt && topn[k] >= n; k++)
            ;
        if (k < 40) {
            for (j = (nt < 40 ? nt : 39); j > k; j--) {
                top[j] = top[j - 1];
                topn[j] = topn[j - 1];
            }
            top[k] = i * 2;
            topn[k] = n;
            if (nt < 40)
                nt++;
        }
    }
    for (k = 0; k < nf; k++)
        for (j = k + 1; j < nf; j++)
            if (f[j].n > f[k].n) {
                struct fsum t = f[k];
                f[k] = f[j];
                f[j] = t;
            }
    printf("profile %lu cycles\n", total);
    for (k = 0; k < nf && k < 25; k++)
        printf("  %5.1f%% %12lu  %s\n", total ? 100.0 * f[k].n / total : 0.0,
               f[k].n, f[k].s ? f[k].s->name : "?");
    for (k = 0; k < nt; k++) {
        s = sym_for(top[k]);
        printf("  pc %08lx %5.1f%%  %s+0x%lx\n", top[k],
               100.0 * topn[k] / total, s ? s->name : "?",
               s ? top[k] - s->value : 0UL);
    }
    memset(prof, 0, MEM_SIZE / 2 * sizeof(unsigned int));
}
