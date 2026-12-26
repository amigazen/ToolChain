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
 *   run [ARG ...]        start the program at hunk 0, A0/D0 = "ARG ...\n"
 *       -> (its output) then exit rc=N cycles=N sp=ok|BAD heap=BYTES
 *          (heap: exec memory still allocated when it returned)
 *   quit
 *
 * ARG, ADDR: decimal, 0x hex, or @SYM for a symbol's address.
 * Cycles count from the first instruction of SYM to its final rts,
 * inclusive.
 *
 * Exec fakes AllocMem/FreeMem/AllocVec/FreeVec with canary guards: a write
 * into a guard zone aborts with the faulting PC (see Host/README.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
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

/* Run until a trap stops the CPU or cycle_limit; returns the cycles used. */
static long run_cpu(void);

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

static void heap_check_write(unsigned int a, int n);

void m68k_write_memory_8(unsigned int a, unsigned int v)
{
    watch(a, 1, v);
    heap_check_write(a, 1);
    mem[ADDR(a)] = (unsigned char) v;
}
void m68k_write_memory_16(unsigned int a, unsigned int v)
{
    watch(a, 2, v);
    heap_check_write(a, 2);
    mem[ADDR(a)] = (unsigned char) (v >> 8);
    mem[ADDR(a + 1)] = (unsigned char) v;
}
void m68k_write_memory_32(unsigned int a, unsigned int v)
{
    watch(a, 4, v);
    heap_check_write(a, 4);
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
#define LIB_DOS         5       /* files, console, DateStamp, GetVar */
#define NLIBS           6
/* Slots per library: AllocVec is LVO -684 = slot 114. */
#define LIB_SLOTS       160     /* up to LVO -960 (GetVar is -906) */
#define FAKE_LIB(l)     (0x00F40000UL + (unsigned long) (l) * 0x1000UL)
#define TRAP_BASE       0x00F80000UL
#define TRAP(l, slot)   (TRAP_BASE + ((unsigned long) (l) * 256 + (slot)) * 2)

/* Guest heap below the stack; canaries catch the first overwrite. */
#define HEAP_BASE       0x00400000UL
#define HEAP_END        0x00E00000UL
#define HEAP_CANARY     0xCACA1A70UL
#define HEAP_MAX_BLOCKS 65536

/*
 * Block: [canary][size][user bytes...][canary]
 * AllocVec returns user; FreeVec reads size from the long before user
 * (Amiga layout).  AllocMem/FreeMem use the same store; FreeMem also
 * checks the caller's size argument.
 */
struct heap_block {
    unsigned long   base;       /* address of first canary */
    unsigned long   user;       /* returned pointer */
    unsigned long   size;       /* user byte count */
    unsigned long   total;      /* bytes of heap the block spans */
    unsigned long   pool;       /* CreatePool() id, 0 for AllocMem/AllocVec */
    int             live;
};
/*
 * Blocks (live and dead) in address order, tiling [heap_start, heap_brk).
 * A free merges a block with dead neighbours and gives a dead top block
 * back to heap_brk; an allocation takes fresh memory, else the first dead
 * block that fits, splitting off what it does not need.
 */
static struct heap_block heap_blocks[HEAP_MAX_BLOCKS];
static int          heap_nblocks;
static unsigned long heap_brk = HEAP_BASE;
static unsigned long heap_used;
static int          heap_silent;    /* 1 while installing canaries */
/* one byte per heap longword: nonzero for a canary word */
static unsigned char heap_guard[(HEAP_END - HEAP_BASE) / 4];

static void heap_die(const char *why, unsigned long addr, unsigned long user)
{
    struct sym     *s;
    unsigned int    pc;

    pc = m68k_get_reg(NULL, M68K_REG_PPC);
    s = sym_for(pc);
    fprintf(stderr, "m68krun: heap %s pc=%08x", why, pc);
    if (s != NULL)
        fprintf(stderr, " %s+0x%lx", s->name, (unsigned long) pc - s->value);
    if (addr != 0)
        fprintf(stderr, " addr=%08lx", addr);
    if (user != 0)
        fprintf(stderr, " block=%08lx", user);
    fprintf(stderr, "\n");
    exit(3);
}

static void heap_raw32(unsigned long a, unsigned long v)
{
    heap_silent = 1;
    m68k_write_memory_32((unsigned int) a, (unsigned int) v);
    heap_silent = 0;
}

static unsigned long heap_get32(unsigned long a)
{
    return m68k_read_memory_32((unsigned int) a);
}

static void heap_mark(unsigned long a, int on)
{
    if (a >= HEAP_BASE && a < HEAP_END)
        heap_guard[(a - HEAP_BASE) >> 2] = (unsigned char) on;
}

/* the block whose span holds a (binary search), or -1 */
static int heap_index(unsigned long a)
{
    int lo, hi, mid;

    lo = 0;
    hi = heap_nblocks - 1;
    while (lo <= hi) {
        mid = (lo + hi) / 2;
        if (a < heap_blocks[mid].base)
            hi = mid - 1;
        else if (a >= heap_blocks[mid].base + heap_blocks[mid].total)
            lo = mid + 1;
        else
            return mid;
    }
    return -1;
}

static void heap_check_write(unsigned int a, int n)
{
    unsigned long   lo, hi, w;
    int             k;

    if (heap_silent || mem == NULL)
        return;
    lo = ADDR(a);
    hi = lo + (unsigned long) n;
    if (hi <= HEAP_BASE || lo >= HEAP_END)
        return;
    for (w = lo & ~3UL; w < hi; w += 4) {
        if (w < HEAP_BASE || w >= HEAP_END || !heap_guard[(w - HEAP_BASE) >> 2])
            continue;
        k = heap_index(w);
        heap_die(k >= 0 && heap_blocks[k].base == w ? "guard write (head)"
                 : "guard write (tail)", lo,
                 k >= 0 ? heap_blocks[k].user : 0);
    }
}

/* make room for an entry at index k (shifting the rest up) */
static int heap_insert(int k)
{
    if (heap_nblocks >= HEAP_MAX_BLOCKS)
        return 0;
    memmove(&heap_blocks[k + 1], &heap_blocks[k],
            (size_t) (heap_nblocks - k) * sizeof heap_blocks[0]);
    heap_nblocks++;
    return 1;
}

static void heap_remove(int k)
{
    memmove(&heap_blocks[k], &heap_blocks[k + 1],
            (size_t) (heap_nblocks - k - 1) * sizeof heap_blocks[0]);
    heap_nblocks--;
}

static unsigned long heap_alloc(unsigned long bytes, unsigned long flags)
{
    unsigned long   need, base, user, rounded;
    int             i, k;
    struct heap_block *b;

    if (bytes == 0)
        bytes = 4;
    rounded = (bytes + 3UL) & ~3UL;
    need = 4 + 4 + rounded + 4;     /* canary, size, user, canary */
    k = -1;
    if (heap_brk + need <= HEAP_END && heap_nblocks < HEAP_MAX_BLOCKS) {
        k = heap_nblocks++;
        heap_blocks[k].base = heap_brk;
        heap_blocks[k].total = need;
        heap_brk += need;
    } else {
        for (i = 0; i < heap_nblocks; i++)
            if (!heap_blocks[i].live && heap_blocks[i].total >= need) {
                k = i;
                break;
            }
        if (k < 0)
            return 0;
        /* split: the rest stays a dead block of its own */
        if (heap_blocks[k].total - need >= 16 && heap_insert(k + 1)) {
            heap_blocks[k + 1].base = heap_blocks[k].base + need;
            heap_blocks[k + 1].total = heap_blocks[k].total - need;
            heap_blocks[k + 1].live = 0;
            heap_blocks[k + 1].user = 0;
            heap_blocks[k + 1].size = 0;
            heap_blocks[k].total = need;
        }
    }
    b = &heap_blocks[k];
    base = b->base;
    user = base + 8;
    heap_used += rounded;
    heap_raw32(base, HEAP_CANARY);
    heap_raw32(base + 4, bytes);
    heap_raw32(base + 8 + rounded, HEAP_CANARY);
    heap_mark(base, 1);
    heap_mark(base + 8 + rounded, 1);
    if (flags & 0x10000UL) {        /* MEMF_CLEAR */
        heap_silent = 1;
        for (i = 0; (unsigned long) i < rounded; i += 4)
            m68k_write_memory_32((unsigned int) (user + i), 0);
        heap_silent = 0;
    }
    b->user = user;
    b->size = bytes;
    b->pool = 0;
    b->live = 1;
    return user;
}

static void heap_free(unsigned long user, unsigned long size, int have_size)
{
    struct heap_block *b;
    unsigned long   stored, rounded;
    int             k;

    if (user == 0)
        return;
    k = heap_index(user - 8);
    if (k < 0 || !heap_blocks[k].live || heap_blocks[k].user != user)
        heap_die("free of unknown block", 0, user);
    b = &heap_blocks[k];
    if (heap_get32(b->base) != HEAP_CANARY)
        heap_die("head canary smashed before free", b->base, user);
    rounded = (b->size + 3UL) & ~3UL;
    if (heap_get32(b->base + 8 + rounded) != HEAP_CANARY)
        heap_die("tail canary smashed before free", b->base + 8 + rounded, user);
    stored = heap_get32(b->base + 4);
    if (stored != b->size)
        heap_die("size word corrupted", b->base + 4, user);
    if (have_size && size != b->size)
        heap_die("FreeMem size mismatch", size, user);
    heap_mark(b->base, 0);
    heap_mark(b->base + 8 + rounded, 0);
    b->live = 0;
    if (heap_used >= rounded)
        heap_used -= rounded;
    /* merge with dead neighbours; a dead top block goes back to heap_brk */
    if (k + 1 < heap_nblocks && !heap_blocks[k + 1].live) {
        heap_blocks[k].total += heap_blocks[k + 1].total;
        heap_remove(k + 1);
    }
    if (k > 0 && !heap_blocks[k - 1].live) {
        heap_blocks[k - 1].total += heap_blocks[k].total;
        heap_remove(k);
        k--;
    }
    if (k == heap_nblocks - 1) {
        heap_brk = heap_blocks[k].base;
        heap_nblocks--;
    }
}

/* exec memory pools: each pooled block is an ordinary guarded block */
static unsigned long pool_next = 0x00F31000UL;  /* fake pool headers */

static void pool_delete(unsigned long pool)
{
    int             k;

    for (k = 0; k < heap_nblocks; k++)
        if (heap_blocks[k].live && heap_blocks[k].pool == pool) {
            heap_free(heap_blocks[k].user, 0, 0);
            k = -1;                     /* merging shifted the table */
        }
}

static void exec_mem_trap(unsigned long lvo)
{
    unsigned long   d0, d1, a0, a1, p;
    int             k;

    d0 = m68k_get_reg(NULL, M68K_REG_D0);
    d1 = m68k_get_reg(NULL, M68K_REG_D1);
    a0 = m68k_get_reg(NULL, M68K_REG_A0);
    a1 = m68k_get_reg(NULL, M68K_REG_A1);
    switch (lvo) {
    case 696:                                   /* CreatePool(d0,d1,d2) */
        m68k_set_reg(M68K_REG_D0, (unsigned int) (pool_next += 16));
        break;
    case 702:                                   /* DeletePool(a0) */
        pool_delete(a0);
        break;
    case 708:                                   /* AllocPooled(a0,d0) */
        p = heap_alloc(d0, 0);
        if (p != 0) {
            k = heap_index(p - 8);
            heap_blocks[k].pool = a0;
        }
        m68k_set_reg(M68K_REG_D0, (unsigned int) p);
        break;
    case 714:                                   /* FreePooled(a0,a1,d0) */
        k = heap_index(a1 - 8);
        if (k >= 0 && heap_blocks[k].live && heap_blocks[k].pool != a0)
            heap_die("FreePooled to the wrong pool", a0, a1);
        heap_free(a1, d0, 1);
        break;
    case 198:                                   /* AllocMem(d0,d1) */
        p = heap_alloc(d0, d1);
        m68k_set_reg(M68K_REG_D0, (unsigned int) p);
        break;
    case 210:                                   /* FreeMem(a1,d0) */
        heap_free(a1, d0, 1);
        break;
    case 216:                                   /* AvailMem(d1) */
        m68k_set_reg(M68K_REG_D0, (unsigned int) (HEAP_END - heap_brk));
        break;
    case 684:                                   /* AllocVec(d0,d1) */
        p = heap_alloc(d0, d1);
        m68k_set_reg(M68K_REG_D0, (unsigned int) p);
        break;
    case 690:                                   /* FreeVec(a1) */
        heap_free(a1, 0, 0);
        break;
    default:
        fprintf(stderr, "m68krun: exec LVO -%lu not faked\n", lvo);
        exit(2);
    }
}

static const char *lib_names[NLIBS] = {
    "exec.library", "mathieeedoubbas.library",
    "mathieeedoubtrans.library", "mathieeesingbas.library",
    "m68krun-hostnet.library", "dos.library"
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

/*
 * dos.library: enough for a C runtime (ac.lib) to run whole programs.
 * Handles are small numbers: 1 is Input() (the file named by
 * M68KRUN_STDIN, else empty), 2 is Output() (host stdout), 3 the
 * standard error stream (host stderr); Open() hands out the rest.
 */
#define DOS_FILES       32
#define FAKE_PROC       0x00F30000UL    /* struct Process */
#define FAKE_CLI        0x00F30400UL    /* struct CommandLineInterface */
#define FAKE_CMDNAME    0x00F30500UL    /* BSTR command name */
#define FAKE_ARGS       0x00F30600UL    /* "args\\n" for run */
static FILE    *dos_fh[DOS_FILES];
/* Locks are small numbers naming a host path; 0 is no lock. */
#define DOS_LOCKS       64
static char    *dos_lock[DOS_LOCKS];

static long lock_new(const char *path)
{
    long            i;

    for (i = 1; i < DOS_LOCKS && dos_lock[i] != NULL; i++)
        ;
    if (i >= DOS_LOCKS)
        return 0;
    dos_lock[i] = strdup(path);
    return i;
}

/* FileInfoBlock fields: type 4, name 8 (108 bytes), protection 116,
 * entry type 120, size 124, blocks 128, date 132. */
static void fib_fill(unsigned long fib, const char *path, struct stat *st)
{
    const char     *base = strrchr(path, '/');
    unsigned long   i;
    long            t = (long) st->st_mtime - 252460800L;
    long            type = S_ISDIR(st->st_mode) ? 2 : -3;

    base = base != NULL && base[1] ? base + 1 : path;
    for (i = 0; i < 260; i++)
        m68k_write_memory_8((unsigned int) (fib + i), 0);
    m68k_write_memory_32((unsigned int) fib, (unsigned int) type);
    m68k_write_memory_32((unsigned int) fib + 4, (unsigned int) type);
    for (i = 0; base[i] && i < 107; i++)
        m68k_write_memory_8((unsigned int) (fib + 8 + i), (unsigned char) base[i]);
    m68k_write_memory_32((unsigned int) fib + 120, (unsigned int) type);
    m68k_write_memory_32((unsigned int) fib + 124, (unsigned int) st->st_size);
    m68k_write_memory_32((unsigned int) fib + 128, (unsigned int) ((st->st_size + 511) / 512));
    m68k_write_memory_32((unsigned int) fib + 132, (unsigned int) (t / 86400));
    m68k_write_memory_32((unsigned int) fib + 136, (unsigned int) (t % 86400 / 60));
    m68k_write_memory_32((unsigned int) fib + 140, (unsigned int) (t % 60 * 50));
}
static long     dos_ioerr;

static void read_cstr(unsigned long a, char *buf, unsigned long n)
{
    unsigned long   i;

    for (i = 0; i + 1 < n; i++)
        if ((buf[i] = (char) m68k_read_memory_8((unsigned int) (a + i))) == 0)
            break;
    buf[i] = 0;
}

static FILE *dos_file(unsigned long h)
{
    if (h == 0 || h >= DOS_FILES)
        return NULL;
    if (h == 1 && dos_fh[1] == NULL) {
        const char     *in = getenv("M68KRUN_STDIN");

        dos_fh[1] = fopen(in != NULL ? in : "/dev/null", "rb");
    }
    return dos_fh[h];
}

static void dos_trap(unsigned long slot)
{
    unsigned long   d1, d2, d3, i;
    long            r;
    char            name[512], name2[512];
    FILE           *f;
    time_t          now;

    d1 = m68k_get_reg(NULL, M68K_REG_D1);
    d2 = m68k_get_reg(NULL, M68K_REG_D2);
    d3 = m68k_get_reg(NULL, M68K_REG_D3);
    r = 0;
    switch (slot * 6) {
    case 30:                                    /* Open(name, mode) */
        read_cstr(d1, name, sizeof name);
        if (strcmp(name, "*") == 0 || strcmp(name, "CONSOLE:") == 0) {
            r = 2;
            break;
        }
        for (i = 4; i < DOS_FILES && dos_fh[i] != NULL; i++)
            ;
        f = NULL;
        if (i < DOS_FILES) {
            if (d2 == 1006)                     /* MODE_NEWFILE */
                f = fopen(name, "w+b");
            else {
                f = fopen(name, "r+b");
                if (f == NULL && d2 == 1005)
                    f = fopen(name, "rb");
                if (f == NULL && d2 == 1004)    /* MODE_READWRITE */
                    f = fopen(name, "w+b");
            }
        }
        if (f == NULL) {
            dos_ioerr = 205;                    /* ERROR_OBJECT_NOT_FOUND */
            break;
        }
        dos_fh[i] = f;
        r = (long) i;
        break;
    case 36:                                    /* Close(fh) */
        if (d1 >= 4 && d1 < DOS_FILES && dos_fh[d1] != NULL) {
            fclose(dos_fh[d1]);
            dos_fh[d1] = NULL;
        }
        r = -1;
        break;
    case 42:                                    /* Read(fh, buf, len) */
        f = dos_file(d1);
        if (f == NULL) {
            r = -1;
            break;
        }
        for (i = 0; i < d3; i++) {
            int             c = getc(f);

            if (c == EOF)
                break;
            m68k_write_memory_8((unsigned int) (d2 + i), (unsigned int) c);
        }
        r = (long) i;
        break;
    case 48:                                    /* Write(fh, buf, len) */
        f = dos_file(d1);
        if (f == NULL) {
            r = -1;
            break;
        }
        for (i = 0; i < d3; i++)
            putc((int) m68k_read_memory_8((unsigned int) (d2 + i)), f);
        fflush(f);
        r = (long) d3;
        break;
    case 54:                                    /* Input() */
        r = 1;
        break;
    case 60:                                    /* Output() */
        r = 2;
        break;
    case 66:                                    /* Seek(fh, pos, mode) */
        f = dos_file(d1);
        if (f == NULL || d1 < 4) {
            dos_ioerr = 212;                    /* ERROR_OBJECT_WRONG_TYPE */
            r = -1;
            break;
        }
        r = ftell(f);
        if (fseek(f, (long) (int) d2, (int) d3 == -1 ? SEEK_SET
                  : (int) d3 == 1 ? SEEK_END : SEEK_CUR) != 0) {
            dos_ioerr = 219;                    /* ERROR_SEEK_ERROR */
            r = -1;
        }
        break;
    case 72:                                    /* DeleteFile(name) */
        read_cstr(d1, name, sizeof name);
        r = remove(name) == 0 ? -1 : 0;
        if (r == 0)
            dos_ioerr = 205;
        break;
    case 78:                                    /* Rename(old, new) */
        read_cstr(d1, name, sizeof name);
        read_cstr(d2, name2, sizeof name2);
        r = rename(name, name2) == 0 ? -1 : 0;
        if (r == 0)
            dos_ioerr = 205;
        break;
    case 132:                                   /* IoErr() */
        r = dos_ioerr;
        break;
    case 192:                                   /* DateStamp(ds) */
        now = time(NULL) - 252460800L;          /* 1978-01-01 epoch */
        m68k_write_memory_32((unsigned int) d1, (unsigned int) (now / 86400));
        m68k_write_memory_32((unsigned int) d1 + 4, (unsigned int) (now % 86400 / 60));
        m68k_write_memory_32((unsigned int) d1 + 8, (unsigned int) (now % 60 * 50));
        r = (long) d1;
        break;
    case 198:                                   /* Delay(ticks) */
        break;
    case 216:                                   /* IsInteractive(fh) */
        r = 0;
        break;
    case 84:                                    /* Lock(name, mode) */
        {
            struct stat     st;

            read_cstr(d1, name, sizeof name);
            if (name[0] == 0)
                strcpy(name, ".");
            if (stat(name, &st) != 0 || (r = lock_new(name)) == 0) {
                dos_ioerr = 205;
                r = 0;
            }
        }
        break;
    case 90:                                    /* UnLock(lock) */
        if (d1 > 0 && d1 < DOS_LOCKS && dos_lock[d1] != NULL) {
            free(dos_lock[d1]);
            dos_lock[d1] = NULL;
        }
        break;
    case 96:                                    /* DupLock(lock) */
        r = lock_new(d1 > 0 && d1 < DOS_LOCKS && dos_lock[d1] != NULL
                     ? dos_lock[d1] : ".");
        break;
    case 102:                                   /* Examine(lock, fib) */
        {
            struct stat     st;
            const char     *path = d1 > 0 && d1 < DOS_LOCKS && dos_lock[d1] != NULL
                                   ? dos_lock[d1] : ".";

            if (stat(path, &st) != 0) {
                dos_ioerr = 205;
                r = 0;
                break;
            }
            fib_fill(d2, path, &st);
            r = -1;
        }
        break;
    case 108:                                   /* ExNext(lock, fib): empty */
        dos_ioerr = 232;                        /* ERROR_NO_MORE_ENTRIES */
        r = 0;
        break;
    case 126:                                   /* CurrentDir(lock) */
        r = 0;
        break;
    case 906:                                   /* GetVar(name, buf, size, flags) */
        {
            const char     *v;

            read_cstr(d1, name, sizeof name);
            v = getenv(name);
            if (v == NULL || d3 == 0) {
                dos_ioerr = 205;
                r = -1;
                break;
            }
            for (i = 0; v[i] && i + 1 < d3; i++)
                m68k_write_memory_8((unsigned int) (d2 + i), (unsigned char) v[i]);
            m68k_write_memory_8((unsigned int) (d2 + i), 0);
            r = (long) i;
        }
        break;
    default:
        fprintf(stderr, "m68krun: dos LVO -%lu not faked\n", slot * 6);
        exit(2);
    }
    if (getenv("M68KRUN_DOSTRACE") != NULL)
        fprintf(stderr, "dos -%lu(%lx,%lx,%lx) = %ld\n", slot * 6, d1, d2, d3, r);
    m68k_set_reg(M68K_REG_D0, (unsigned int) r);
}

static void fake_process_init(void)
{
    static const char cmd[] = "prog";
    unsigned long   i;

    for (i = 0; i < 0x700; i++)
        m68k_write_memory_8((unsigned int) (FAKE_PROC + i), 0);
    m68k_write_memory_32(FAKE_PROC + 172, FAKE_CLI >> 2);      /* pr_CLI */
    m68k_write_memory_32(FAKE_PROC + 156, 1);                  /* pr_CIS */
    m68k_write_memory_32(FAKE_PROC + 160, 2);                  /* pr_COS */
    m68k_write_memory_32(FAKE_PROC + 224, 3);                  /* pr_CES */
    /* tc_SPLower / tc_SPUpper: the 64 KB below STACK_TOP that loading
     * leaves free (StackSwap exchanges them) */
    m68k_write_memory_32(FAKE_PROC + 58, STACK_TOP - 0x10000UL);
    m68k_write_memory_32(FAKE_PROC + 62, STACK_TOP);
    m68k_write_memory_32(FAKE_LIB(LIB_EXEC) + 276, FAKE_PROC); /* ThisTask */
    m68k_write_memory_32(FAKE_CLI + 16, FAKE_CMDNAME >> 2);    /* cli_CommandName */
    m68k_write_memory_8(FAKE_CMDNAME, (unsigned int) strlen(cmd));
    for (i = 0; cmd[i]; i++)
        m68k_write_memory_8((unsigned int) (FAKE_CMDNAME + 1 + i), (unsigned char) cmd[i]);
    dos_fh[2] = stdout;
    dos_fh[3] = stderr;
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
        else if (slot == 198 / 6 || slot == 210 / 6 || slot == 216 / 6
                 || slot == 684 / 6 || slot == 690 / 6
                 || (slot >= 696 / 6 && slot <= 714 / 6)) {
            exec_mem_trap(slot * 6);
        }
        else if (slot == 294 / 6)               /* FindTask(a1) */
            m68k_set_reg(M68K_REG_D0, FAKE_PROC);
        else if (slot == 732 / 6) {             /* StackSwap(a0) */
            /* struct StackSwapStruct: stk_Lower, stk_Upper, stk_Pointer.
             * The caller goes on at stk_Pointer; the old bounds and the
             * stack pointer it would have had go into the structure. */
            unsigned long sss = m68k_get_reg(NULL, M68K_REG_A0);
            unsigned long sp = m68k_get_reg(NULL, M68K_REG_A7);
            unsigned long ret = m68k_read_memory_32((unsigned int) sp);
            unsigned long lo = m68k_read_memory_32((unsigned int) sss);
            unsigned long hi = m68k_read_memory_32((unsigned int) (sss + 4));
            unsigned long np = m68k_read_memory_32((unsigned int) (sss + 8));

            m68k_write_memory_32((unsigned int) sss,
                                 m68k_read_memory_32(FAKE_PROC + 58));
            m68k_write_memory_32((unsigned int) (sss + 4),
                                 m68k_read_memory_32(FAKE_PROC + 62));
            m68k_write_memory_32((unsigned int) (sss + 8), sp + 4);
            m68k_write_memory_32(FAKE_PROC + 58, lo);
            m68k_write_memory_32(FAKE_PROC + 62, hi);
            m68k_write_memory_32((unsigned int) (np - 4), ret);
            m68k_set_reg(M68K_REG_A7, np - 4);
        }
        else if (slot == 306 / 6)               /* SetSignal(d0,d1): none */
            m68k_set_reg(M68K_REG_D0, 0);
        else if (slot == 132 / 6 || slot == 138 / 6) /* Forbid/Permit */
            ;
        else if (slot >= 558 / 6 && slot <= 576 / 6) {
            /* Init/Obtain/Release/AttemptSemaphore: one task, never held */
            if (slot == 576 / 6)
                m68k_set_reg(M68K_REG_D0, 1);
        }
        else if (slot == 624 / 6) {             /* CopyMem(a0,a1,d0) */
            unsigned long s0 = m68k_get_reg(NULL, M68K_REG_A0);
            unsigned long d0 = m68k_get_reg(NULL, M68K_REG_A1);
            unsigned long n0 = m68k_get_reg(NULL, M68K_REG_D0);

            for (i = 0; i < n0; i++)
                m68k_write_memory_8((unsigned int) (d0 + i),
                                    m68k_read_memory_8((unsigned int) (s0 + i)));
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
    else if (l == LIB_DOS) {
        dos_trap(slot);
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
static void print_pc_trace(void);

void m68krun_instr_hook(unsigned int pc)
{
    if (pc_trace) {
        if (pc < pc_last || pc > pc_last + 10)
            pc_ring[pc_ring_n++ % PC_RING] = pc;
        pc_last = pc;
    }
    if (pc >= TRAP_BASE && pc < TRAP(NLIBS, 0)) {
        lib_trap((pc - TRAP_BASE) / 2 / 256, (pc - TRAP_BASE) / 2 % 256);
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
    cycles = run_cpu();

    if (stop_reason == 0) {
        printf("timeout cycles=%ld\n", cycles);
        return;
    }
    if (stop_reason == 2) {
        printf("exception %u pc=%08x cycles=%ld\n",
               (unsigned) ((stop_pc - EXC_BASE) / 2),
               m68k_read_memory_32(m68k_get_reg(NULL, M68K_REG_A7) + 2),
               cycles);
        print_pc_trace();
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

/*
 * run [ARG ...]: start the program as AmigaDOS does, at the first code
 * hunk with A0 = the argument line ("ARG ARG\n") and D0 its length.
 * Its Output() is this program's stdout; the answer line follows it.
 */
static void do_run(char **tok, int ntok)
{
    unsigned long   sp, len, i;
    long            cycles;
    int             k;
    const char     *a;

    len = 0;
    for (k = 1; k < ntok; k++) {
        if (k > 1)
            m68k_write_memory_8((unsigned int) (FAKE_ARGS + len++), ' ');
        for (a = tok[k]; *a && len < 0x700; a++)
            m68k_write_memory_8((unsigned int) (FAKE_ARGS + len++), (unsigned char) *a);
    }
    m68k_write_memory_8((unsigned int) (FAKE_ARGS + len++), '\n');
    m68k_write_memory_8((unsigned int) (FAKE_ARGS + len), 0);

    sp = STACK_TOP - 4;
    m68k_write_memory_32(sp, RET_SENTINEL);
    m68k_set_reg(M68K_REG_SR, 0x0000);
    for (i = 0; i < 8; i++)
        m68k_set_reg((m68k_register_t) (M68K_REG_D0 + i), 0xD0D0D0D0UL + i);
    for (i = 0; i < 7; i++)
        m68k_set_reg((m68k_register_t) (M68K_REG_A0 + i), 0xA0A0A0A0UL + i);
    m68k_set_reg(M68K_REG_A0, FAKE_ARGS);
    m68k_set_reg(M68K_REG_D0, (unsigned int) len);
    m68k_set_reg(M68K_REG_A6, FAKE_LIB(LIB_EXEC));
    m68k_set_reg(M68K_REG_A7, sp);
    m68k_set_reg(M68K_REG_PC, hunk_base[0]);

    stop_reason = 0;
    cycles = 0;
    cycles = run_cpu();
    fflush(stdout);
    if (stop_reason == 0)
        printf("timeout cycles=%ld\n", cycles);
    else if (stop_reason == 2)
        printf("exception %u pc=%08x cycles=%ld\n",
               (unsigned) ((stop_pc - EXC_BASE) / 2),
               m68k_read_memory_32(m68k_get_reg(NULL, M68K_REG_A7) + 2), cycles),
        fflush(stdout), print_pc_trace();
    else
        printf("exit rc=%d cycles=%ld sp=%s heap=%lu\n",
               (int) m68k_get_reg(NULL, M68K_REG_D0), cycles,
               m68k_get_reg(NULL, M68K_REG_A7) == sp + 4 ? "ok" : "BAD",
               heap_used);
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
    /* Heap starts after the loaded image (page-aligned), below HEAP_END. */
    {
        unsigned long h;

        h = (load_ptr + 0xFFFFUL) & ~0xFFFFUL;
        if (h < HEAP_BASE)
            h = HEAP_BASE;
        if (h >= HEAP_END) {
            fprintf(stderr, "m68krun: no room for heap after image\n");
            return 1;
        }
        heap_brk = h;
    }

    m68k_init();
    m68k_set_cpu_type(cpu);
    m68k_pulse_reset();
    fake_os_init();
    fake_process_init();
    m68k_write_memory_32(4, FAKE_LIB(LIB_EXEC));        /* SysBase */
    m68k_write_memory_16(FAKE_LIB(LIB_EXEC) + 296,      /* AttnFlags */
                         cpu == M68K_CPU_TYPE_68000 ? 0
                         : cpu == M68K_CPU_TYPE_68010 ? 1
                         : cpu == M68K_CPU_TYPE_68020 ? 3
                         : cpu == M68K_CPU_TYPE_68030 ? 7 : 15);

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
        else if (strcmp(tok[0], "run") == 0)
            do_run(tok, ntok);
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

static long run_cpu(void)
{
    long            cycles = 0;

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
    return cycles;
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

/* -T: the last control transfers before an exception, oldest first. */
static void print_pc_trace(void)
{
    unsigned        k;
    struct sym     *ps;

    if (!pc_trace)
        return;
    for (k = pc_ring_n > PC_RING ? pc_ring_n - PC_RING : 0; k < pc_ring_n; k++) {
        unsigned long a = pc_ring[k % PC_RING];

        ps = sym_for(a);
        fprintf(stderr, "  trace %08lx %s+%lu\n", a,
                ps ? ps->name : "?", ps ? a - ps->value : 0UL);
    }
}
