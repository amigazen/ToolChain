#!/usr/bin/env python3
"""Execute AC-compiled code on Musashi and check it against Python.

    AC (host) -> .s -> A68k (host build) -> .o -> m68krun (Musashi)

Each TEST below names a C file in src/unittest/exec/, the functions to call,
their argument/return kinds and a Python reference.  Every function is
called with edge-case and random arguments; results, callee-saved
registers and stack balance are checked, and 680x0 cycle counts are
reported (--cycles) so code-generation changes can be measured.

Run from github/TCC/src/ac:  make test-exec   (or python3 scripts/m68k_exec.py)
"""
import argparse
import math
from fractions import Fraction
import os
import random
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOLS = os.path.join(ROOT, 'build', 'host-tools')
# AC_EXEC_OUT: another directory, for runs side by side
OUT = os.environ.get('AC_EXEC_OUT') or os.path.join(ROOT, 'build', 'exec')
M64 = (1 << 64) - 1
M32 = (1 << 32) - 1

# ---------------------------------------------------------------- kinds
# Each kind: (number of stacked longwords, to-longwords, Python domain)


def u32(v):
    return v & 0xFFFFFFFF


def s32(v):
    v &= M32
    return v - (1 << 32) if v >> 31 else v


def s64(v):
    v &= M64
    return v - (1 << 64) if v >> 63 else v


def s8(v):
    v &= 0xFF
    return v - 0x100 if v >> 7 else v


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v >> 15 else v


ARG = {
    'll': lambda v: [(v >> 32) & M32, v & M32],
    'ull': lambda v: [(v >> 32) & M32, v & M32],
    'i': lambda v: [v & M32],
    'u': lambda v: [v & M32],
    's': lambda v: [v & M32],          # promoted to int on the stack
    'uc': lambda v: [v & M32],
    'sh': lambda v: [v & M32],         # shift count
    'n': lambda v: [v & M32],          # small loop count
    'k': lambda v: [v & M32],          # small buffer offset, 0..7
    'd': lambda v: [dbits(v) >> 32, dbits(v) & M32],
    'f': lambda v: [v & M32],          # float bit pattern in a long
}


def dbits(x):
    return struct.unpack('>Q', struct.pack('>d', x))[0]


def bdouble(b):
    return struct.unpack('>d', struct.pack('>Q', b & M64))[0]


def fbits(x):
    return struct.unpack('>I', struct.pack('>f', x))[0]


def bfloat(b):
    return struct.unpack('>f', struct.pack('>I', b & M32))[0]


def ret_value(kind, d0, d1):
    if kind == 'll':
        return s64((d0 << 32) | d1)
    if kind == 'ull':
        return (d0 << 32) | d1
    if kind == 'i':
        return s32(d0)
    if kind == 'u':
        return d0
    if kind in ('d', 'da'):                     # double: compared as bits
        return (d0 << 32) | d1
    if kind == 'f':
        return d0
    raise ValueError(kind)


def dincdec(a):
    """t_dincdec step by step: a++; ++a; old = a--; old * 2.0 + a"""
    a = a + 1.0
    a = a + 1.0
    old = a
    a = a - 1.0
    return old * 2.0 + a


# -math=68881 keeps doubles in FPU registers at FPU precision (SAS/C
# style, unless -fpstrict): double results are then checked to 4 ulp.
FPU_LOOSE = [False]


def same(kind, got, want):
    """Exact for every kind but 'da' (C formula vs host libm: 4 ulp)."""
    if kind == 'd' and FPU_LOOSE[0]:
        kind = 'da'
    if kind == 'f' and FPU_LOOSE[0]:
        if got == want or ((got | want) & 0x7FFFFFFF) == 0:
            return True
        if (got ^ want) & 0x80000000:
            return False
        return abs(got - want) <= 4     # float bit patterns: 4 ulp
    if kind != 'da':
        return got == want
    g, w = bdouble(got), bdouble(want)
    return g == w or abs(g - w) <= 4 * abs(math.ulp(w))


EDGE64 = [0, 1, 2, 3, 7, 10, 255, 256, 65535, 65536, 65537, 1000000,
          0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0x1FFFFFFFF,
          10 ** 12, 10 ** 18, 0x123456789ABCDEF0, (1 << 63) - 1, 1 << 63]
EDGE64 += [-x for x in EDGE64]
EDGE32 = [0, 1, -1, 2, -2, 127, -128, 255, 32767, -32768, 65535, 65536,
          0x7FFFFFFF, -0x80000000, 1000000, -1000000]


EDGED = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 2.0, 3.0, 10.0, 0.1, -0.1,
         1e-300, -1e-300, 1e300, -1e300, 3.141592653589793, 123456.789,
         2.0 ** 31, -2.0 ** 31, 2.0 ** 31 - 1, 2.5, -2.5, 1.5, -1.5,
         4503599627370496.5, 1e-10, 65536.0, 0.75]
EDGEF = [0.0, -0.0, 1.0, -1.0, 0.5, 2.0, 3.0, 0.1, -0.1, 1e-30, 1e30,
         -1e30, 3.1415927, 16777216.0, 16777217.0, -2.5, 1.5, 65536.0]


def rand_double(rnd):
    r = rnd.random()
    if r < .3:
        return rnd.uniform(-1000, 1000)
    if r < .5:
        return float(rnd.randint(-100000, 100000))
    if r < .6:
        return rnd.randint(-64, 64) / 8.0
    return rnd.choice([1, -1]) * rnd.random() * 2.0 ** rnd.randint(-60, 60)


def domain(kind, rnd, n):
    if kind == 'd':
        return EDGED + [rand_double(rnd) for _ in range(n)]
    if kind == 'f':
        return [fbits(x) for x in EDGEF] + [
            fbits(bfloat(fbits(rand_double(rnd) % 1e30))) for _ in range(n)]
    if kind in ('ll', 'ull'):
        vals = [x & M64 if kind == 'ull' else s64(x) for x in EDGE64]
        for _ in range(n):
            bits = rnd.choice([8, 16, 17, 31, 32, 33, 48, 63, 64])
            v = rnd.getrandbits(bits)
            vals.append(v if kind == 'ull' else s64(v if rnd.random() < .5 else -v))
        return vals
    if kind == 'i':
        return EDGE32 + [s32(rnd.getrandbits(32)) for _ in range(n)]
    if kind == 'u':
        return [x & M32 for x in EDGE32] + [rnd.getrandbits(32) for _ in range(n)]
    if kind == 's':
        return [-32768, -1, 0, 1, 32767] + [s16(rnd.getrandbits(16)) for _ in range(n)]
    if kind == 'uc':
        return [0, 1, 127, 128, 255] + [rnd.getrandbits(8) for _ in range(n)]
    if kind == 'sh':
        return list(range(64))
    if kind == 'n':
        return [0, 1, 2, 10, 100, 1000]
    if kind == 'k':
        return list(range(8))
    raise ValueError(kind)


def cdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def cmod(a, b):
    return a - cdiv(a, b) * b


def cmpbits(a, b):
    return ((a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3
            | (a == b) << 4 | (a != b) << 5)


def nonzero(*idx):
    return lambda args: all(args[i] != 0 for i in idx)


def no_overflow_div(args):
    return args[1] != 0 and not (args[0] == -(1 << 63) and args[1] == -1)


# --------------------------------------------------------------- tests
# name: (arg kinds, return kind, reference, optional argument filter)
TESTS = {
    'exec_longlong.c': {
        't_add': (['ll', 'll'], 'll', lambda a, b: s64(a + b)),
        't_ll_idxadd': (['ll', 'll'], 'll', lambda a, b: _ll_idxadd(a, b)),
        't_sub': (['ll', 'll'], 'll', lambda a, b: s64(a - b)),
        't_mul': (['ll', 'll'], 'll', lambda a, b: s64(a * b)),
        't_div': (['ll', 'll'], 'll', lambda a, b: s64(cdiv(a, b)), no_overflow_div),
        't_mod': (['ll', 'll'], 'll', lambda a, b: s64(cmod(a, b)), no_overflow_div),
        't_umul': (['ull', 'ull'], 'ull', lambda a, b: (a * b) & M64),
        't_udiv': (['ull', 'ull'], 'ull', lambda a, b: a // b, nonzero(1)),
        't_umod': (['ull', 'ull'], 'ull', lambda a, b: a % b, nonzero(1)),
        't_neg': (['ll'], 'll', lambda a: s64(-a)),
        't_and': (['ll', 'll'], 'll', lambda a, b: s64(a & b)),
        't_or': (['ll', 'll'], 'll', lambda a, b: s64(a | b)),
        't_xor': (['ll', 'll'], 'll', lambda a, b: s64(a ^ b)),
        't_not': (['ll'], 'll', lambda a: s64(~a)),
        't_shl': (['ll', 'sh'], 'll', lambda a, n: s64(a << n)),
        't_shr': (['ll', 'sh'], 'll', lambda a, n: s64(a >> n)),
        't_ushr': (['ull', 'sh'], 'ull', lambda a, n: a >> n),
        't_lt': (['ll', 'll'], 'i', lambda a, b: int(a < b)),
        't_eq': (['ll', 'll'], 'i', lambda a, b: int(a == b)),
        't_ult': (['ull', 'ull'], 'i', lambda a, b: int(a < b)),
        't_from_int': (['i'], 'll', lambda i: i),
        't_from_uint': (['u'], 'll', lambda u: u),
        't_from_short': (['s'], 'll', lambda s: s),
        't_from_uchar': (['uc'], 'll', lambda c: c),
        't_cast_int': (['i'], 'll', lambda i: i),
        't_to_long': (['ll'], 'i', lambda a: s32(a)),
        't_mix_add': (['ll', 'i'], 'll', lambda a, i: s64(a + i)),
        't_mix_mul': (['ll', 'i'], 'll', lambda a, i: s64(a * i)),
        't_mix_unsigned': (['ll', 'ull'], 'ull', lambda a, b: (a + b) & M64),
        't_arg_widen': (['i'], 'll', lambda i: 2 * i),
        't_arg_const': ([], 'll', lambda: -6),
        't_sum_to': (['n'], 'll', lambda n: sum(i * i for i in range(1, n + 1))),
        't_neg_keep': (['ll'], 'll', lambda a: a),
        't_not_keep': (['ll'], 'll', lambda a: s64(~a)),
        't_shl1': (['ll'], 'll', lambda a: s64(a << 1)),
        't_shl3': (['ll'], 'll', lambda a: s64(a << 3)),
        't_shl5': (['ll'], 'll', lambda a: s64(a << 5)),
        't_shl32': (['ll'], 'll', lambda a: s64(a << 32)),
        't_shl40': (['ll'], 'll', lambda a: s64(a << 40)),
        't_shl63': (['ll'], 'll', lambda a: s64(a << 63)),
        't_shr1': (['ll'], 'll', lambda a: a >> 1),
        't_shr3': (['ll'], 'll', lambda a: a >> 3),
        't_shr31': (['ll'], 'll', lambda a: a >> 31),
        't_shr32': (['ll'], 'll', lambda a: a >> 32),
        't_shr45': (['ll'], 'll', lambda a: a >> 45),
        't_shr63': (['ll'], 'll', lambda a: a >> 63),
        't_ushr1': (['ull'], 'ull', lambda a: a >> 1),
        't_ushr33': (['ull'], 'ull', lambda a: a >> 33),
        't_shl_llcount': (['ll', 'sh'], 'll', lambda a, n: s64(a << n)),
        't_int_shl_llcount': (['i', 'sh'], 'i', lambda i, n: s32(i << (n & 31))),
        't_addeq': (['ll', 'll'], 'll', lambda a, b: s64(a + b)),
        't_subeq': (['ll', 'll'], 'll', lambda a, b: s64(a - b)),
        't_muleq': (['ll', 'll'], 'll', lambda a, b: s64(a * b)),
        't_diveq': (['ll', 'll'], 'll', lambda a, b: s64(cdiv(a, b)), no_overflow_div),
        't_modeq': (['ll', 'll'], 'll', lambda a, b: s64(cmod(a, b)), no_overflow_div),
        't_andeq': (['ll', 'll'], 'll', lambda a, b: s64(a & b)),
        't_oreq': (['ll', 'll'], 'll', lambda a, b: s64(a | b)),
        't_xoreq': (['ll', 'll'], 'll', lambda a, b: s64(a ^ b)),
        't_shleq': (['ll', 'sh'], 'll', lambda a, n: s64(a << n)),
        't_shreq': (['ll', 'sh'], 'll', lambda a, n: a >> n),
        't_ushreq': (['ull', 'sh'], 'ull', lambda a, n: a >> n),
        't_udiveq': (['ull', 'ull'], 'ull', lambda a, b: a // b, nonzero(1)),
        't_umodeq': (['ull', 'ull'], 'ull', lambda a, b: a % b, nonzero(1)),
        't_addeq_int': (['ll', 'i'], 'll', lambda a, i: s64(a + i)),
        't_addeq_ptr': (['ll', 'll'], 'll', lambda a, b: s64(a + b)),
        't_cmpbr': (['ll', 'll'], 'i', lambda a, b: cmpbits(a, b)),
        't_ucmpbr': (['ull', 'ull'], 'i', lambda a, b: cmpbits(a, b)),
        't_cmpconst': (['ll'], 'i', lambda a: (a < 0) | (a > 0) << 1 | (a == 0) << 2
                       | (a < 100000) << 3 | (a >= -5) << 4 | (a <= 1 << 32) << 5),
        't_not_ll': (['ll'], 'i', lambda a: int(not a)),
        't_land_ll': (['ll', 'll'], 'i', lambda a, b: int(bool(a and b))),
        't_lor_ll': (['ll', 'll'], 'i', lambda a, b: int(bool(a or b))),
        't_max': (['ll', 'll'], 'll', lambda a, b: max(a, b)),
        't_popcount': (['ull'], 'i', lambda a: bin(a).count('1')),
        't_int_lt_uns': (['i', 'u'], 'i', lambda i, u: int((i & M32) < u)),
        't_arr': (['ll', 'i'], 'll', lambda a, i: s64(s64(3 * a) ^ ~a)),
        't_member': (['ll', 'll'], 'll', lambda a, b: s64(s64(a - b) + 1)),
        't_via_ptr': (['ll', 'll'], 'll', lambda a, b: s64(a + b)),
        't_preinc': (['ll'], 'll', lambda a: s64(a + 1)),
        't_postdec': (['ll'], 'll', lambda a: s64(a - 1 + a)),
        't_call_cmp': (['ll', 'll'], 'i', lambda a, b: int(a < b)),
        't_call_truth': (['ll'], 'i', lambda a: 1 if a else 2),
        't_loop_shift': (['ull'], 'll', lambda a: max(a.bit_length() - 1, 0)),
        't_uldiveq': (['u', 'u'], 'u', lambda a, b: a // b, nonzero(1)),
    },
}

def c32div(a, b):
    return s32(cdiv(a, b))


def no_overflow_div32(args):
    return args[1] != 0 and not (args[0] == -(1 << 31) and args[1] == -1)


def asshift_ref(a, n):
    """exec_long32.c t_asshift"""
    um = (a & 0xFFFF) >> 1
    sm = s16(s16(a) >> 3)
    uc = ((a & 0xFF) << 2) & 0xFF
    r = ((a >> 8) & 0xFFFF) >> (n & 7)
    r = (r << 9) & 0xFFFF
    return s32(um + sm * 3 + uc * 5 + r * 7)


def spass_ref(a, b):
    """exec_long32.c t_spass: structs passed by value."""
    def sbig(x0, x5, c, k):
        return s32(x0 + 1 + x5 * 3 + c * 5 + k * 7)
    x0, x5, c = s32(a), s32(a + 5), s8(b)
    r = s32(sbig(x0, x5, c, b & 0xFFFF) + sbig(x0, x5, c, 3))
    r = s32(r + x0)
    sm = s8(a) + s8(b) * 3 + s16(a) * 5 + s8(a >> 8) * 7 + s16(b) * 11
    return s32(r + sm)


TESTS['exec_string.c'] = {
    't_s_memcpy': (['i', 'i'], 'i', lambda a, b: 0),
    't_s_memmove': (['i', 'i'], 'i', lambda a, b: 0),
    't_s_memset': (['i', 'i'], 'i', lambda a, b: 0),
    't_s_strcpy': (['i', 'i'], 'i', lambda a, b: 0),
    't_s_strcmp': (['i', 'i'], 'i', lambda a, b: 0),
    't_x_memcpy': (['i', 'i'], 'i', lambda a, b: 0),
    't_x_memmove': (['i', 'i'], 'i', lambda a, b: 0),
    't_x_memset': (['i', 'i'], 'i', lambda a, b: 0),
    't_x_strcpy_lit': (['i', 'i'], 'i', lambda a, b: 0),
}


def _heap_ref(x, y):
    """exec_heap.c t_heap: two AllocVec, fill, free; AvailMem is back."""
    h = 0
    for i in range(8):
        h = s32(h * 31 + ((x + i) & 0xFF))
    return h


TESTS['exec_heap.c'] = {
    't_heap': (['i', 'i'], 'i', _heap_ref),
}


TESTS['exec_long32.c'] = {
    't_kdiv7': (['i'], 'i', lambda a: c32div(a, 7)),
    't_kmod7': (['i'], 'i', lambda a: s32(cmod(a, 7))),
    't_kdivu7': (['u'], 'u', lambda a: a // 7),
    't_kmodu7': (['u'], 'u', lambda a: a % 7),
    't_kdiv32767': (['i'], 'i', lambda a: c32div(a, 32767)),
    't_kmod32767': (['i'], 'i', lambda a: s32(cmod(a, 32767))),
    't_kdivu65535': (['u'], 'u', lambda a: a // 65535),
    't_kmodu65535': (['u'], 'u', lambda a: a % 65535),
    't_kexpr': (['i', 'i'], 'i', lambda a, b: s32(c32div(s32(a + b), 255) + cmod(s32(a - b), 3))),
    't_nc_uc_mem': (['i'], 'u', lambda a: a & 0xFF),
    't_nc_sc_mem': (['i'], 'i', lambda a: s8(a)),
    't_nc_us_mem': (['i'], 'u', lambda a: a & 0xFFFF),
    't_nc_ss_mem': (['i'], 'i', lambda a: s16(a)),
    't_nc_uc_ret': (['i'], 'u', lambda a: a & 0xFF),
    't_nc_sc_ret': (['i'], 'i', lambda a: s8(a)),
    't_nc_uc_reg': (['i'], 'u', lambda a: (a + 1) & 0xFF),
    't_nc_sc_reg': (['i'], 'i', lambda a: s8(a + 1)),
    't_nc_us_reg': (['i'], 'u', lambda a: (a + 1) & 0xFFFF),
    't_nc_ss_reg': (['i'], 'i', lambda a: s16(a + 1)),
    't_nc_uc_int': (['i'], 'u', lambda a: a & 0xFF),
    't_nc_sc_int': (['i'], 'i', lambda a: s8(a)),
    't_nc_us_int': (['i'], 'u', lambda a: a & 0xFFFF),
    't_nc_ss_int': (['i'], 'i', lambda a: s16(a)),
    't_nc_uc_expr': (['i'], 'u', lambda a: (a * 3 + 1) & 0xFF),
    't_nc_sc_expr': (['i'], 'i', lambda a: s8(a ^ 0x55)),
    't_nc_uc_cmp': (['i'], 'i', lambda a: int((a & 0xFF) > 127)),
    't_nc_uc_add': (['i'], 'i', lambda a: (a & 0xFF) + 1),
    't_nc_uc_u': (['i'], 'u', lambda a: a & 0xFF),
    't_rg_ormix': (['i'], 'i', lambda a: s16(a) | 5),
    't_rg_hook': (['i', 'i', 'i'], 'i',
                  lambda a, b, c: s32(a * 100000 - (a + c) + 100 * (b if b else (a - b) & 0xFF))),
    't_rg_negu': (['i'], 'i', lambda a: -(a & 0xFF)),
    't_rg_relhook': (['i', 'i'], 'i', lambda a, b: s32((7 << (b & 31)) | int(1 > int(a == 200)))),
    't_rg_compl': (['i'], 'i', lambda a: 1),
    't_rg_shlu': (['i'], 'i', lambda b: int(s32(b << 8) <= 65536)),
    't_rg_scus': (['i'], 'i', lambda a: s8(a) & 0xFFFF),
    't_rg_shlneg': (['i', 'i'], 'i', lambda a, b: int(s32(a << (b & 31)) < 0)),
    't_rg_addneg': (['i'], 'i', lambda a: int(s32(s8(a) + 2147483647) >= 0)),
    't_rg_notmul': (['i'], 'i', lambda a: int((a & 0xFF) == 0)),
    't_rg_charu': (['i'], 'i', lambda a: int(s8(a) <= 2)),
    't_rg_modne': (['i', 'i'], 'i', lambda a, b: int(int(a != 10) != 32767 % ((b & 32767) | 1))),
    't_rg_mulmod': (['i', 'i', 'i'], 'i',
                    lambda a, b, c: s32(c | (32840 % ((s32(b * int(c != a)) & 32767) | 1)))),
    't_rg_hookus': (['i', 'i', 'i'], 'i',
                    lambda a, b, c: ((s16(b) if b else c & 0xFF) & 0xFFFF) if a else 5),
    't_rg_usmul': (['i'], 'i', lambda a: ((a & 0xFF) * -255) & 0xFFFF),
    't_rg_charshort': (['i'], 'i', lambda a: s8(a)),
    't_rg_complit': (['i'], 'i', lambda a: s32(a + 3 + a + 2 + 1 + s16(a))),
    't_rg_structcopy': (['i'], 'i', lambda a: s32(a - 7)),
    't_rg_memreg': (['i'], 'i', lambda a: s32(a + a + 1)),
    't_rg_castdim': (['i'], 'i', lambda a: s32(8 + (a & 0xff))),
    't_rg_udivc': (['i'], 'i', lambda a: s32(0x1FFFFFFF - 0x0FFFFFFF + (1 if (a & 0xFFFFFFFF) > 0x1FFFFFFF else 0))),
    't_lmul': (['i', 'i'], 'i', lambda a, b: s32(a * b)),
    't_lmulu': (['u', 'u'], 'u', lambda a, b: (a * b) & M32),
    't_ldiv': (['i', 'i'], 'i', c32div, no_overflow_div32),
    't_lmod': (['i', 'i'], 'i', lambda a, b: s32(cmod(a, b)), no_overflow_div32),
    't_ldivu': (['u', 'u'], 'u', lambda a, b: a // b, nonzero(1)),
    't_lmodu': (['u', 'u'], 'u', lambda a, b: a % b, nonzero(1)),
    't_ldiveq': (['i', 'i'], 'i', c32div, no_overflow_div32),
    't_lmodeq': (['i', 'i'], 'i', lambda a, b: s32(cmod(a, b)), no_overflow_div32),
    't_ldivueq': (['u', 'u'], 'u', lambda a, b: a // b, nonzero(1)),
    't_lmodueq': (['u', 'u'], 'u', lambda a, b: a % b, nonzero(1)),
    't_lmuleq': (['i', 'i'], 'i', lambda a, b: s32(a * b)),
    't_ldiv10': (['i'], 'i', lambda a: c32div(a, 10)),
    't_lmod10': (['i'], 'i', lambda a: s32(cmod(a, 10))),
    't_ldivu10': (['u'], 'u', lambda a: a // 10),
    't_ldiv7': (['i'], 'i', lambda a: c32div(a, 7)),
    't_lmul10': (['i'], 'i', lambda a: s32(a * 10)),
    't_lt_uns': (['i', 'u'], 'i', lambda i, u: int((i & M32) < u)),
    't_ptr_lt': (['u', 'u'], 'i', lambda p, q: int(p < q)),
    't_ldiv8': (['i'], 'i', lambda a: c32div(a, 8)),
    't_lmod8': (['i'], 'i', lambda a: s32(cmod(a, 8))),
    't_ldiv2': (['i'], 'i', lambda a: c32div(a, 2)),
    't_ldiv255': (['i'], 'i', lambda a: c32div(a, 255)),
    't_ldivu255': (['u'], 'u', lambda a: a // 255),
    't_lmodu255': (['u'], 'u', lambda a: a % 255),
    't_ldivu8': (['u'], 'u', lambda a: a // 8),
    't_lmodu8': (['u'], 'u', lambda a: a % 8),
    't_ldiv65536': (['i'], 'i', lambda a: c32div(a, 65536)),
    't_cmul_m3': (['i'], 'i', lambda a: s32(a * 3)),
    't_cmul_m5': (['i'], 'i', lambda a: s32(a * 5)),
    't_cmul_m6': (['i'], 'i', lambda a: s32(a * 6)),
    't_cmul_m7': (['i'], 'i', lambda a: s32(a * 7)),
    't_cmul_m9': (['i'], 'i', lambda a: s32(a * 9)),
    't_cmul_m10': (['i'], 'i', lambda a: s32(a * 10)),
    't_cmul_m12': (['i'], 'i', lambda a: s32(a * 12)),
    't_cmul_m15': (['i'], 'i', lambda a: s32(a * 15)),
    't_cmul_m24': (['i'], 'i', lambda a: s32(a * 24)),
    't_cmul_m100': (['i'], 'i', lambda a: s32(a * 100)),
    't_cmul_m120': (['i'], 'i', lambda a: s32(a * 120)),
    't_cmul_m255': (['i'], 'i', lambda a: s32(a * 255)),
    't_cmul_m1000': (['i'], 'i', lambda a: s32(a * 1000)),
    't_cmul_mn3': (['i'], 'i', lambda a: s32(a * -3)),
    't_cmul_mn12': (['i'], 'i', lambda a: s32(a * -12)),
    't_cmul_m4660': (['i'], 'i', lambda a: s32(a * 4660)),
    't_cmul_m65793': (['i'], 'i', lambda a: s32(a * 65793)),
    't_cmul_m1234567': (['i'], 'i', lambda a: s32(a * 1234567)),
    't_cmul_live': (['i', 'i'], 'i', lambda a, b: s32(a * 7 + b * 12 + a * b)),
    't_ldiveq8': (['i'], 'i', lambda a: c32div(a, 8)),
    't_lmodeq8': (['i'], 'i', lambda a: s32(cmod(a, 8))),
    't_ldivueq8': (['u'], 'u', lambda a: a // 8),
    't_lmodueq8': (['u'], 'u', lambda a: a % 8),
    't_cbig': (['i'], 'i', lambda a: s32(262144 + a)),
    't_cbig2': (['i'], 'i', lambda a: s32(60000 + a)),
    't_ucmul': (['i'], 'i', lambda a: (a & 0xFF) * 300),
    't_shadd': (['i'], 'i', lambda a: s16(a) + 30000),
    't_spass': (['i', 'i'], 'i', lambda a, b: spass_ref(a, b)),
    't_asshift': (['i', 'i'], 'i', lambda a, n: asshift_ref(a, n)),
    't_hookw': (['i', 'i'], 'i', lambda j, d: s32((j & M32) - (d & M32)) if (j & M32) > (d & M32) else 0),
    't_usidx': (['i', 'i'], 'i', lambda a, c: (c & 0xFF) + ((c >> 8) & 0xFF) * 256 + (((a & 0xFF) + 2) & 0xFFFF) * 65536),
}

def _as3(a, p, b):
    return a * 100 + p * 10 + b


def _lb_mix(x, y):
    S = s32
    def one(a, pv): return S(a * 10 + pv + 1000)
    def two(a, b): return S(a * 3 + b * 5 + 2000)
    def three(a, pv, b, qv): return S(a * 7 + pv * 11 + b * 13 + qv * 17 + 3000)
    def plain(a, b): return S(a * 31 - b)
    v = [S(x), S(y), S(x ^ y)]
    s = 0
    t = S(x + 1)
    u = S(y - 1)
    for i in range(3):
        s = S(s + three(one(t, v[i]), v[(i + 1) % 3], S(plain(u, i) + two(i, t)), v[i]))
        s = S(s * 3 + two(s, u) + t + u)
        t = S(t + three(i, v[2], s, v[0]))
    return S(s ^ t ^ u)


def _as_loop(n, k, v, m, once):
    s, t, u = 0, 1, v
    for i in range(6):
        s = s32(s + n * i + k)
        t = s32(t * 3 + u)
        u = s32(u ^ s)
        n = s32(n - 1)
        k = s32(k + 2)
        m = s32(m + n)
    return s32(s + t * 5 + u * 7 + n * 11 + k * 13 + m * 17 + once)


def _many(n):
    def f(x, y):
        v = [x, y] + [(y if k & 1 else x) + k - 1 for k in range(2, n)]
        return s32(sum(a * (i + 1) for i, a in enumerate(v)) + y)
    return f


def _logic_widen(x, y):
    uc0, uc1, us0, us1 = x & 0xFF, y & 0xFF, x & 0xFFFF, y & 0xFFFF
    sc0, sc1 = (uc0 ^ 0x80) - 0x80, (uc1 ^ 0x80) - 0x80
    r = 0
    for d in (uc0 & ~0x40, uc0 | -65, us0 & ~0x40, us0 ^ -3, uc0 | uc1,
              us0 ^ us1, sc0 & sc1, sc0 | uc1, uc0 & 0xBF, sc0 & 0xF0,
              (uc0 & uc1) | 0x81):
        r = r * 3 + d
    return r


def _narrow_widen(x, y):
    def sx(v):
        return ((v & 0xFFFF) ^ 0x8000) - 0x8000

    def div(a, b):
        q = abs(a) // abs(b)
        return q if (a < 0) == (b < 0) else -q
    uc0, uc1, us0, us1 = x & 0xFF, y & 0xFF, x & 0xFFFF, (y | 1) & 0xFFFF
    ss0, ss1 = sx(x), sx(y | 1)
    r = 0
    for d in (div(ss0 * 960, ss1),
              ss0 * 300 - div(ss0 * 300, ss1) * ss1,
              div(ss0, ss1), us0 // us1, us0 % us1, uc0 % (uc1 | 1),
              ss0 * 300 if y & 2 else ss1, uc0 if y & 4 else -1,
              uc0 if y & 4 else uc1, us0 if y & 1 else ss1):
        r = r * 3 + d
    r = (r + 1) * 3 + (uc0 & ~0x40)
    ub, uw = (x + 3) & 0xFF, us0
    r = r * 3 + ub
    r = r * 3 + uw
    r = r * 3 + ub
    ub = (ub + 1) & 0xFF
    uw = (uw + 5) & 0xFFFF
    r = (r * 3 + uw + ub + uw) & 0xFFFFFFFF
    return (r ^ 0x80000000) - 0x80000000


def _label_block(x, y):
    return 100 if x & 1 else 105 if y & 1 else 112


TESTS['exec_asmreg.c'] = {
    't_many8': (['i', 'i'], 'i', _many(8)),
    't_many9': (['i', 'i'], 'i', _many(9)),
    't_many11': (['i', 'i'], 'i', _many(11)),
    't_as_loop': (['i', 'i'], 'i',
                  lambda x, y: s32(_as_loop(x, y, s32(x - y), x ^ y, s32(x * 3 + y + 9))
                                   + x * 3 * 19 + (y + 9) * 23)),
    't_lb_mix': (['i', 'i'], 'i', _lb_mix),
    't_as3': (['i', 'i'], 'i', lambda x, y: s32(_as3(x, y, x - y))),
    't_as_mix': (['i', 'i'], 'i',
                 lambda x, y: s32((x ^ y) + x * 3 + y * 5 + (x + y) * 7 + y * y * 11)),
    't_as_char': (['i', 'i'], 'i',
                  lambda x, y: s32(s8(x) * 100 + s16(y) * 10 + x + y)),
    't_as_nest': (['i', 'i'], 'i', lambda x, y: s32(_as3(x, x - y, y) + y * y)),
    't_lb_global': (['i', 'i'], 'i', lambda x, y: s32(x * 10 + y + 1000 + x * 3 + y * 5 + 2000)),
    't_lb_static': (['i', 'i'], 'i', lambda x, y: s32(x * 10 + y + 1000 + x * 3 + y * 5 + 2000)),
    't_lb_static2': (['i', 'i'], 'i', lambda x, y: s32(x * 10 + y + 1000 + x * 3 + y * 5 + 2000)),
    't_lb_local': (['i', 'i'], 'i', lambda x, y: s32(x * 10 + y + 1000 + y * 3 + x * 5 + 2000)),
    't_lb_param': (['i', 'i'], 'i', lambda x, y: s32((y * 10 + (x - y) + 1000) * 2 + x * 8 + 2000)),
    't_as_live': (['i', 'i'], 'i',
                  lambda x, y: s32(_as3(x + 1, x * y, y + 2) + _as3(y + 2, x - y, x + 1)
                                   + (x + 1) + (y + 2) * 3 + (x * y) * 5 + (x - y) * 7
                                   + ((x + 1) ^ (y + 2)) * 11)),
    # as_open(&lib): A6 library pointer used as base->open and return base
    't_as_open': (['i', 'i'], 'i', lambda x, y: s32(s16(s16(x) + 1))),
    # result type of a pragma call whose prototype comes before the pragma
    't_res_arrow': (['i', 'i'], 'i',
                    lambda x, y: s32(x * 3 + y * 5 + (x ^ y) * 7 + (x - y) * 24 + y * 17)),
    't_res_store': (['i', 'i'], 'i', lambda x, y: s32((x + 1) * 3 + (x ^ y) + y)),
    't_res_ll': (['i', 'i'], 'll', lambda x, y: s64(((x & M32) << 32 | (y & M32)) + 1)),
    't_res_dbl': (['i', 'i'], 'i', lambda x, y: 805 if x & 1 else 797),
}

def _st_loop(n, k):
    s = 0
    while n > 0:
        n -= 1
        s = s32(s + n * k + (s >> 3))
    return s


def _st_rec(n, acc):
    while n > 0:
        acc = s32(acc + n * 3)
        n -= 1
    return acc


def _st_live(x, y):
    a = s32(x * 7)
    b = s32(y + 3)
    c = s32(a - b)
    c = s32(c + _st_loop(b & 7, a) + s32(c - a))
    return s32(a + b * 3 + c * 5)


TESTS['exec_static.c'] = {
    't_st_mix': (['i', 'i'], 'i',
                 lambda x, y: s32(x * 3 + s8(x) + y * 5 + s8(y) * 7 + (x ^ y) * 11
                                  + s16(x + y) * 13)),
    't_st_char': (['i', 'i'], 'i',
                  lambda x, y: s32(s8(x) * 100 + (y & 255) * 10 + s16(x - y))),
    't_st_ptr': (['i', 'i'], 'i',
                 lambda x, y: s32((s32((x & 15) - y) if x & 1 else _st_loop(x & 15, y))
                                  + s32(y - x) + _st_loop(y & 7, x))),
    't_st_rec': (['i', 'i'], 'i', lambda x, y: _st_rec(x & 31, y)),
    't_st_kr': (['i', 'i'], 'i', lambda x, y: s32(x * 9 - y)),
    't_st_live': (['i', 'i'], 'i', _st_live),
}

def _bf_sum(a, k, m, c):
    return s32(a * 3 + k * 5 + m * 7 + c * 11)


def _fr_locals(x, y):
    b1 = [s8(x + i) for i in range(4)]
    b2 = [s8(y - i) for i in range(4)]
    b3 = [s8(x ^ i) for i in range(4)]
    b4 = [s8(y + i * 3) for i in range(4)]
    def add(p, q, r, s):
        return s32(p[0] + q[1] * 2 + r[2] * 3 + s[3] * 4)
    u = s32(x * 3); w = s32(x + 7)
    u = s32(u + add(b1, b2, b3, b4))
    v = s32(y + u)
    w = s32(v * 3); u = s32(v + 7)
    return s32(u * 5 + w + add(b4, b3, b2, b1))


def _xj(x, y):
    if x < 0 or y < 0:
        return 8713
    if x == y:
        return 8712
    if (x & 7) == 3:
        return 8713
    return s32(s32(x * 2 + y) * 7)


def _leaf(x, y):
    f1 = s16(x); f2 = s16(x & 1); v = x; f3 = 0
    g1 = s16(y); g2 = s16(y & 2); w = y; g3 = s16(x + y)
    f1 = s16(f1 | g1); f3 = s16(f3 | g3)
    if g2:
        if not f2 or w < v:
            v = w; f2 = 1
    return s32(f1 + f2 * 3 + v * 5 + f3 * 7)


def _vt(x, y):
    a, b = x, y
    def alias(q, yy):
        nonlocal a, b
        r = 0
        if a != 0:
            r = a
        if q == 'a':
            a = yy
        elif q == 'b':
            b = yy
        r = s32(r + a * 3)
        if b > 2:
            r = s32(r + b)
        return r
    r1 = alias('a' if x & 1 else None, s32(y + 1))
    r2 = alias('b', x)
    return s32(r1 * 3 + r2 + a + b)


def _va(x, y):
    def s8(v):
        v &= 0xff
        return v - 256 if v & 0x80 else v

    def vsum(*a):
        r = 0
        for v in a:
            r = s32(r * 7 + v)
        return r
    p0, p5 = s8(x), s8(y)
    odd = s32(vsum(x, y, s32(x ^ y)) + s32(s32(s8(p0 + 1) * 7 + y) * 7 + p5)
              + s32(vsum(p0, p5) * 3))
    return s32(odd * 5 + vsum(s32(x + y)))


def _ll_idxadd(a, b):
    m = (1 << 64) - 1
    r = 0
    for i in range(8):
        v = ((a & m) + i + ((b & m) * (i + 1))) & m
        r ^= s64(v + i)
    return s64(r)


def _cdiv(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def _licm(x, y):
    n, m, s, k, u = (x & 7) + 2, (y & 3) + 1, 0, y, x & 0xFFFFFFFF
    for i in range(n):
        for j in range(m):
            k5 = s32(k * 5)
            s = s32(s + _cdiv(i * 7, 3) + (k5 - _cdiv(k5, 11) * 11) + u % 9)
            if j == 1:
                k = s32(k + 1)
        s = s32(s + _cdiv(s32(x * 3), 2))
    return s


def _cmod(a, b):
    return a - _cdiv(a, b) * b


def _divmod(x, y):
    d = (y & 0xFF) + 1
    if y & 0x100:
        d = -d
    q, r = _cdiv(x, d), _cmod(x, d)
    ux, ud = x & 0xFFFFFFFF, (y & 0xFFF) + 1
    return s32(q * 7 + r * 3 + ((ux // ud) * 5 + ux % ud))


def _andorder(x, y):
    pure = lambda v: 0 if v < 0 else _cdiv(s32(v * 3), 7)
    s = 0
    for n in range(6):
        if pure(s32(x + n)) > 2 and y > n:
            s += 1
        if pure(s32(y - n)) < 5 or x < n:
            s += 10
        if (s32(x + n) & 1) and y > n:
            s += 100
    return s + 6 * 1000


def _licm2(x, y):
    d, hz, s = y & 3, x & 3, 0
    for b in range(4):
        for a in range(5):
            if d:
                s = s32(s + a + _cdiv(1000, d))
            else:
                s = s32(s - a)
            if hz and b < hz:
                t = _cdiv(b * 255, hz)
                h = ((b & 0xFFFFFFFF) * 2654435761 & 0xFFFFFFFF) >> 13 & 255
                s = s32(s + _cdiv(t * 200, 255) + h // 8)
            else:
                s = s32(s ^ _cmod(x, 7))
    return s


def _wmul(x, y):
    a, b = s16(x), s16(y)
    ua, ub, c = x & 0xFFFF, y & 0xFFFF, y & 0xFF
    s = s32(a * b)
    s ^= s32(ua * ub)
    s = s32(s + c * a)
    s = s32(s - (x & 0x7FFF) * _cmod(y, 1000))
    s ^= s32(((x & 0xFFFFFFFF) >> 17) * ub)
    s = s32(s + ((x & 255) - 128) * ((y >> 20) + 1))
    return s


def _sqrtf_ref(x, y):
    import struct
    f32 = lambda v: struct.unpack('>f', struct.pack('>f', v))[0]
    r = f32(f32(f32(float(x & 0xFFFFF)) ** 0.5) * 1024.0)
    return s32(int(r) + int(f32(f32(float(y & 0xFFFF)) / 8.0) * 8.0) * 4096)


def _notcall(x, y):
    k, h = y & 3, s16(x)
    s = int(h == 0) + int((x & 0x10000) == 0) * 2 + int((y & 0xFF) == 0) * 4
    if k == (x & 3):
        s += 8
    if (y & 3) != k:
        s += 16
    return s


def _inl6(x, y):
    st = {'ch': 0}
    arr = [[0] * 6 for _ in range(4)]

    def pick(a, b):
        if s8(a) != s8(b):
            return 0
        st['ch'] = s8(a)
        return 1
    n = 0
    for i in range(4):
        if pick(x + i, y) == 0:
            n = s32(n + 3)
        else:
            n = s32(n + st['ch'])
        if pick(x, y - i):
            n ^= 0x55
    g = s32(x * 3)
    n = s32(n + g)
    c = s8(x)
    n = s32(n + (c if y < 0 else s32(y + c)))
    m = y & 7
    if m == 1:
        n = s32(n + 1)
    elif m == 3:
        n = s32(n - 7)
    elif m not in (0, 2, 4):
        n ^= 9
    w = [s32(x * i + y) for i in range(5)]
    h = s16(n)
    k = (y & 1) + 1
    arr[k][0] = n
    arr[k][k] = x
    arr[k][k - 1] = s32(arr[k][k - 1] + 1)
    for i in range(6):
        arr[k][i] = s32(arr[k][i] + i)
    for i in range(6):
        n = s32(n + arr[k][i])
    for i in range(5):
        n = s32(n + w[i])
    return s32(n + h)


def _bcse(x, y):
    a, b = [0] * 5, [0] * 5
    for i in range(5):
        a[i] = s32(x + i * 3)
        b[i] = s16(y - i)
        if (x + i) & 1:
            continue
        c1 = s8(a[i] + b[i])
        a[i] = s32(a[i] + c1)
    s = 0
    i = 0
    while i < 4:
        s = s32(s + a[i] * 3 + b[i])
        i += 1
        s = s32(s + a[i] - b[i])
        i += 1
    return s


def _widen(x, y):
    u32 = lambda v: v & 0xFFFFFFFF
    us, ss, uc, sc = x & 0xFFFF, s16(y), y & 0xFF, s8(x)
    a, b, c, d = us, us, u32(ss), uc
    r = u32((a >> 3) + b * 3 + (c >> 4) * 5 + d * 7)
    a, c = u32(sc), uc
    return s32(u32(r + (a >> 2) * 11 + c * 13))


TESTS['exec_frame.c'] = {
    't_bf_init': (['i', 'i'], 'i',
                  lambda x, y: s32(_bf_sum(x, 1, 0, y) + _bf_sum(2, 0, 17, 3) * 13
                                   + 5 * 100 + 9 * 1000 + 11 * 10000)),
    't_fr_locals': (['i', 'i'], 'i', _fr_locals),
    't_xj': (['i', 'i'], 'i', _xj),
    't_leaf': (['i', 'i'], 'i', _leaf),
    't_vt': (['i', 'i'], 'i', _vt),
    't_va': (['i', 'i'], 'i', lambda x, y: _va(x, y)),
    't_widen': (['i', 'i'], 'i', lambda x, y: _widen(x, y)),
    't_licm': (['i', 'i'], 'i', lambda x, y: _licm(x, y)),
    't_divmod': (['i', 'i'], 'i', lambda x, y: _divmod(x, y)),
    't_bcse': (['i', 'i'], 'i', lambda x, y: _bcse(x, y)),
    't_licm2': (['i', 'i'], 'i', lambda x, y: _licm2(x, y)),
    't_wmul': (['i', 'i'], 'i', lambda x, y: _wmul(x, y)),
    't_notcall': (['i', 'i'], 'i', lambda x, y: _notcall(x, y)),
    't_inl6': (['i', 'i'], 'i', lambda x, y: _inl6(x, y)),
    't_andorder': (['i', 'i'], 'i', lambda x, y: _andorder(x, y)),
    't_memcmp': (['i', 'i'], 'i', lambda x, y: 0),
    't_sqrtf': (['i', 'i'], 'i', lambda x, y: _sqrtf_ref(x, y)),
    't_gccva': (['i', 'i'], 'i', lambda x, y: s32((x & 7) * 100 + (y & 7) * 10 + 1 + 200 + (x & 3) * 10 + (y & 3) - (x & 15) - 4)),
    't_typeof': (['i', 'i'], 'i', lambda x, y: s32(4 * 100000 + 4 * 10000 + 1000 + 200 + 20 + 2 + (x & 0xFF) + 1 + 65 + 3 + 7 + 1 + 2 - 1 + 65 + 4 + s16(y))),
}

TESTS['exec_regargs.c'] = {
    't_ra2': (['i', 'i'], 'i', lambda x, y: s32(x * 3 + y)),
    't_ra2_expr': (['i', 'i'], 'i', lambda x, y: s32((x + y) * 3 + (x - y))),
    't_ra2_calls': (['i', 'i'], 'i', lambda x, y: s32(x * x * 3 + y * y)),
    't_ra2_const': (['i'], 'i', lambda x: s32(21 + x)),
    't_ra_mixed': (['i', 'i'], 'i', lambda x, y: s32(x + y * 5 + (x + 1) * 7 + y * 11)),
    't_ra_ptrfirst': (['i', 'i'], 'i',
                      lambda x, y: s32(x - y + x * 3 + y * 5 + (x - y) * 7)),
    't_ra_char': (['i', 'i'], 'i',
                  lambda x, y: s32(s8(x) * 100 + s16(y) * 10 + x + y)),
    't_ra_many': (['i', 'i'], 'i',
                  lambda x, y: s32(x + y * 2 + (x + y) * 3 + x * x * 4 + 15)),
    't_ra_fptr': (['i', 'i'], 'i',
                  lambda x, y: s32(y + x * 5 + y * y * 7 + (x ^ y) * 11)),
    't_ra_loop': (['i', 'i'], 'i', lambda n, k: s32(sum([1, 2, 3, 4][i & 3] * k + (n & 63) + k
                                                         for i in range(n & 63))
                                                     + (n & 63) + k)),
    't_ra_live': (['i', 'i'], 'i',
                  lambda x, y: s32((x + 1) * 3 + (y + 2) + (x + 1) * (y + 2))),
}

# Calls that run a state sequence instead of a pure function.
# ---------------------------------------------------------------- float
def fpu_op(op):
    """a op b as a 68881 gives it: exact, to 64 bits, then to a double"""
    def f(a, b):
        r = op(a, b)
        if '-math=68881' not in sys.argv or not math.isfinite(r) or r == 0:
            return r
        q = op(Fraction(a), Fraction(b))
        if q == 0:
            return r
        n, d = abs(q.numerator), q.denominator
        k = n.bit_length() - d.bit_length() - 64
        u = Fraction(2) ** k
        if abs(q) >= u * 2 ** 64:
            u *= 2
        return float(round(q / u) * u)      # both round halves to even
    return f


def D(f):
    """Reference returning a double, compared as its bit pattern."""
    def g(*a):
        try:
            return dbits(f(*a))
        except (OverflowError, ValueError, ZeroDivisionError):
            return None
    return g


def Fb(f):
    """Reference returning a float bit pattern (single rounding)."""
    def g(*a):
        return fbits(f(*[bfloat(x) for x in a]))
    return g


def fin_f(*vals):
    try:
        return all(math.isfinite(v) for v in vals)
    except TypeError:
        return False


def f_ok(fn):
    """Filter: float operation with a finite, normal (or zero) result."""
    def g(args):
        try:
            r = fn(*[bfloat(x) for x in args])
            fbits(r)
        except (OverflowError, ZeroDivisionError):
            return False
        return r == 0 or abs(r) >= 1.2e-38
    return g


def d_finite(fn):
    def g(args):
        try:
            r = fn(*args)
        except (OverflowError, ValueError, ZeroDivisionError):
            return False
        return math.isfinite(r)
    return g


def trunc32(x):
    return -2.0 ** 31 <= x < 2.0 ** 31


def single(x):
    return bfloat(fbits(x))


def floor_d(x):
    return math.copysign(float(math.floor(x)), x) if math.isfinite(x) else x


def ceil_d(x):
    return math.copysign(float(math.ceil(x)), x) if math.isfinite(x) else x


def frexp_m(x):
    return math.frexp(x)[0]


def frexp_e(x):
    return math.frexp(x)[1]


def cmp_bits(i):
    """Reference for exec_float.c t_cmpd/t_cmpf (NaN compares unordered)."""
    q = s32(i) >> 1
    x = math.nan if i & 1 else float(math.fmod(q, 3))   # C % truncates
    y = math.nan if i & 4 else 1.0
    v = [x < y, x <= y, x > y, x >= y, x == y, x != y]
    v = v + v + [not (x > y), not (x >= y)]
    return sum(1 << k for k, b in enumerate(v) if b)


TESTS['exec_float.c'] = {
    't_dadd': (['d', 'd'], 'd', D(fpu_op(lambda a, b: a + b)),
              d_finite(lambda a, b: a + b)),
    't_dsub': (['d', 'd'], 'd', D(fpu_op(lambda a, b: a - b)),
              d_finite(lambda a, b: a - b)),
    't_dmul': (['d', 'd'], 'd', D(fpu_op(lambda a, b: a * b)),
              d_finite(lambda a, b: a * b)),
    't_ddiv': (['d', 'd'], 'd', D(fpu_op(lambda a, b: a / b)),
              d_finite(lambda a, b: a / b)),
    't_dneg': (['d'], 'd', D(lambda a: -a)),
    't_dcmp': (['d', 'd'], 'i', cmpbits),
    't_d2l': (['d'], 'i', lambda a: int(a), lambda a: trunc32(a[0])),
    't_l2d': (['i'], 'd', D(float)),
    't_ftab': (['i'], 'f', lambda i: fbits([-1.5, 2.5, 1.0 / 3.0, -math.inf, math.inf,
                                            3.0, 3.0, -0.25][i & 7])),
    't_cmpd': (['i'], 'i', lambda i: cmp_bits(i)),
    't_cmpf': (['i'], 'i', lambda i: cmp_bits(i)),
    't_ll2d': (['ll'], 'd', D(float)),
    't_ull2d': (['ull'], 'd', D(float)),
    't_u2d': (['u'], 'd', D(float)),
    't_d2ll': (['d'], 'll', lambda a: int(a), lambda a: abs(a[0]) < 2.0 ** 63),
    't_d2ull': (['d'], 'ull', lambda a: int(a), lambda a: -1.0 < a[0] < 2.0 ** 64),
    't_d2u': (['d'], 'u', lambda a: int(a), lambda a: -1.0 < a[0] < 2.0 ** 32),
    't_ll2f': (['ll'], 'f', lambda i: fbits(float(i))),
    't_f2ll': (['f'], 'll', lambda a: int(bfloat(a)), lambda a: abs(bfloat(a[0])) < 2.0 ** 63),
    't_llmix': (['ll', 'd'], 'd', D(lambda i, a: float(i) + a), d_finite(lambda i, a: float(i) + a)),
    't_llarg': (['ll'], 'd', D(lambda i: float(i) * 0.5)),
    't_llstat': (['i'], 'll', lambda i: [1 << 40, 3 * 10 ** 9, -3, 10 ** 12, -10 ** 15,
                                          0x123456789 * 0x1000, -256, 1 << 40][i & 7]),
    't_dstat': (['i'], 'd', D(lambda i: [5.0, 3e9, 2.0 ** 64, 2.0 ** 40][i & 3])),
    't_arg_l2d': (['i'], 'd', D(lambda i: float(i) * 2.0 + 3.0)),
    't_arg_d2l': (['d'], 'i', lambda a: int(a), lambda a: trunc32(a[0])),
    't_arg_l2f': (['i'], 'f', lambda i: fbits(float(i))),
    't_d2f': (['d'], 'f', lambda a: fbits(a),
              lambda a: a[0] == 0 or 1.2e-38 <= abs(a[0]) < 3.4e38),
    't_f2d': (['f'], 'd', D(bfloat)),
    't_fadd': (['f', 'f'], 'f', Fb(lambda a, b: a + b), f_ok(lambda a, b: a + b)),
    't_fsub': (['f', 'f'], 'f', Fb(lambda a, b: a - b), f_ok(lambda a, b: a - b)),
    't_fmul': (['f', 'f'], 'f', Fb(lambda a, b: a * b), f_ok(lambda a, b: a * b)),
    't_fdiv': (['f', 'f'], 'f', Fb(lambda a, b: a / b), f_ok(lambda a, b: a / b)),
    't_fneg': (['f'], 'f', Fb(lambda a: -a)),
    't_f2l': (['f'], 'i', lambda a: int(bfloat(a)), lambda a: trunc32(bfloat(a[0]))),
    't_l2f': (['i'], 'f', lambda i: fbits(float(i))),
    't_fconv_live': (['i'], 'f', lambda i: fbits(1.0 / struct.unpack('>f', struct.pack('>f', float(i | 1)))[0])),
    't_fcmp': (['f', 'f'], 'i', lambda a, b: cmpbits(bfloat(a), bfloat(b))),
    't_mix': (['d', 'i'], 'd', D(lambda a, i: a * i + 1.0), d_finite(lambda a, i: a * i + 1.0)),
    't_poly': (['d'], 'd', D(lambda x: ((2.0 * x + 3.0) * x - 4.5) * x + 0.25),
              d_finite(lambda x: x ** 3 * 2.0)),
    't_harmonic': (['n'], 'd', D(lambda n: sum_harmonic(n))),
    't_dopeq': (['d', 'd'], 'd', D(lambda a, b: ((a + b) * b - 1.0) / 2.0),
                d_finite(lambda a, b: (a + b) * b)),
    't_dincdec': (['d'], 'd', D(lambda a: dincdec(a)),
                  lambda a: abs(a[0]) < 1e300),
    't_fopeq': (['f', 'f'], 'f', Fb(lambda a, b: single(single(a + b) * b)),
                f_ok(lambda a, b: (a + b) * b)),
    't_dmem': (['d', 'i'], 'd', D(lambda a, i: (a * 2.0 - a) + (i & 3)),
               lambda a: abs(a[0]) < 1e300),
    't_dtruth': (['d'], 'i', lambda a: 1 if a else 2),
    't_dnot': (['d'], 'i', lambda a: int(not a)),
    't_sin': (['d'], 'd', D(math.sin), lambda a: abs(a[0]) < 1e10),
    't_cos': (['d'], 'd', D(math.cos), lambda a: abs(a[0]) < 1e10),
    't_tan': (['d'], 'd', D(math.tan), lambda a: abs(a[0]) < 1e10),
    't_atan': (['d'], 'd', D(math.atan)),
    't_asin': (['d'], 'd', D(math.asin), lambda a: abs(a[0]) <= 1),
    't_acos': (['d'], 'd', D(math.acos), lambda a: abs(a[0]) <= 1),
    't_sinh': (['d'], 'd', D(math.sinh), lambda a: abs(a[0]) < 700),
    't_cosh': (['d'], 'd', D(math.cosh), lambda a: abs(a[0]) < 700),
    't_tanh': (['d'], 'd', D(math.tanh)),
    't_exp': (['d'], 'd', D(math.exp), lambda a: abs(a[0]) < 700),
    't_log': (['d'], 'd', D(math.log), lambda a: a[0] > 0),
    't_log10': (['d'], 'd', D(math.log10), lambda a: a[0] > 0),
    't_sqrt': (['d'], 'd', D(math.sqrt), lambda a: a[0] >= 0),
    't_pow': (['d', 'd'], 'd', D(math.pow),
              lambda a: a[0] > 0 and abs(a[1]) < 50 and d_finite(math.pow)(a)),
    't_floor': (['d'], 'd', D(floor_d)),
    't_ceil': (['d'], 'd', D(ceil_d)),
    't_fabs': (['d'], 'd', D(math.fabs)),
    't_ldexp': (['d', 'sh'], 'd', D(math.ldexp), d_finite(math.ldexp)),
    't_frexpm': (['d'], 'd', D(frexp_m)),
    't_frexpe': (['d'], 'i', frexp_e),
    't_modff': (['d'], 'd', D(lambda x: math.modf(x)[0])),
    't_modfi': (['d'], 'd', D(lambda x: math.modf(x)[1])),
    't_fmod': (['d', 'd'], 'd', D(math.fmod), lambda a: a[1] != 0),
    't_atan2': (['d', 'd'], 'da', D(math.atan2)),
    't_fpsqrt': (['d'], 'd', D(math.sqrt), lambda a: a[0] >= 0),
    't_fppow': (['d', 'd'], 'd', D(math.pow),
                lambda a: a[0] > 0 and abs(a[1]) < 50 and d_finite(math.pow)(a)),
    't_keep': (['d', 'n'], 'd', D(lambda x, n: keep_ref(x, n)),
               lambda a: a[0] >= 0 and a[1] <= 100),
}


def sum_harmonic(n):
    s = 0.0
    for i in range(1, n + 1):
        s += 1.0 / i
    return s


def keep_ref(x, n):
    s = 0.0
    for i in range(n):
        s = s + math.sqrt(x + i)
    return s + n


# exec_builtin.c: the buffers and the weighted sum the C side returns
def _bsum(buf):
    return sum(v * (i + 1) for i, v in enumerate(buf))


def bcpy(doff, soff, n, gn=96):
    src = [(i * 7 + 3) & 255 for i in range(gn)]
    dst = [0xEE] * gn
    dst[doff:doff + n] = src[soff:soff + n]
    return _bsum(dst)


def bset(doff, c, n):
    dst = [0xEE] * 96
    dst[doff:doff + n] = [c & 255] * n
    return _bsum(dst)


def _builtin_tests():
    t = {}
    gcpy = [('c1ee', 0, 0, 1), ('c2ee', 0, 0, 2), ('c3ee', 0, 0, 3),
            ('c4ee', 0, 0, 4), ('c5ee', 0, 0, 5), ('c7ee', 0, 0, 7),
            ('c8ee', 0, 0, 8), ('c9ee', 0, 0, 9), ('c15ee', 0, 0, 15),
            ('c16ee', 2, 4, 16), ('c17ee', 0, 0, 17), ('c31ee', 0, 0, 31),
            ('c32ee', 0, 0, 32), ('c33ee', 0, 0, 33), ('c63ee', 0, 0, 63),
            ('c64ee', 0, 0, 64), ('c65ee', 0, 0, 65),
            ('c1oo', 1, 3, 1), ('c2oo', 1, 3, 2), ('c3oo', 1, 3, 3),
            ('c4oo', 1, 3, 4), ('c7oo', 1, 3, 7), ('c8oo', 1, 3, 8),
            ('c9oo', 1, 3, 9), ('c33oo', 1, 3, 33), ('c64oo', 5, 1, 64),
            ('c2eo', 2, 1, 2), ('c5eo', 2, 1, 5), ('c8oe', 1, 2, 8),
            ('c9oe', 1, 2, 9), ('c40eo', 0, 3, 40)]
    for name, d, s_, n in gcpy:
        t[name] = (['k'], 'i', lambda k, d=d, s_=s_, n=n: bcpy(d, s_, n))
    for n in (1, 4, 8, 9, 32):
        t['p%d' % n] = (['k'], 'i', lambda k, n=n: bcpy(k, k ^ 5, n))
    for name, d, s_, n in [('l4ee', 0, 0, 4), ('l9oo', 1, 1, 9),
                           ('l8eo', 0, 1, 8), ('l33oe', 1, 2, 33),
                           ('l64ee', 2, 4, 64)]:
        t[name] = (['k'], 'i', lambda k, d=d, s_=s_, n=n: bcpy(d, s_, n, 80))
    for name, d, c, n in [('s1e', 0, 0, 1), ('s4e', 0, 0, 4),
                          ('s7e', 0, 0x5A, 7), ('s9o', 1, 0, 9),
                          ('s16o', 3, 0xA5, 16), ('s33o', 1, 0x80, 33),
                          ('s64e', 2, 255, 64), ('s65e', 0, -2, 65),
                          ('s3o', 5, 0x7F, 3)]:
        t[name] = (['k'], 'i', lambda k, d=d, c=c, n=n: bset(d, c, n))
    for name, c, n in [('q2', 0x11, 2), ('q8', 0x80, 8), ('q40', 0, 40)]:
        t[name] = (['k'], 'i', lambda k, c=c, n=n: bset(k, c, n))
    t['rcpy'] = (['k'], 'i', lambda k: 3)
    t['rset'] = (['k'], 'i', lambda k: 6)
    t['vset'] = (['k'], 'i', lambda k: bset(1, k * 37, 10))
    t['t_abs'] = (['i'], 'i', lambda x: s32(abs(x)))
    t['t_labs'] = (['i'], 'i', lambda x: s32(abs(x)))
    t['t_absreg'] = (['i'], 'i',
                     lambda x: s32(abs(s32(x - 3)) * 2 + s32(x - 3)))
    t['t_initstr'] = (['k'], 'i', initstr_ref)
    t['t_initaggr'] = (['k'], 'i', initaggr_ref)
    return t


def _wsum(bs):
    return sum(v * (i + 1) for i, v in enumerate(bs))


def _cstr(text, size):
    b = list(text.encode()) + [0]
    return (b + [0] * size)[:size]


def initstr_ref(k):
    return s32(_wsum(_cstr('abc', 7)) + _wsum(_cstr('hello', 6)) * 3
               + _wsum([0] * 70) * 5 + _wsum([ord('x'), ord('y'), 0, 0, 0]) * 7
               + _wsum(list(b'xyz')) * 11 + _wsum(_cstr('pq', 9)) * 13
               + 6 * 1000 + s8(k))


def initaggr_ref(k):
    # struct ipt { long x; short y; char c; char d[5]; }: 4+2+1+5 = 12
    p = [0, 0, 0, 5] + [0] * 8
    r = [0, 0, 0, 1, 0, 2, 3] + _cstr('ab', 5)
    part = []
    for v in [9, k, 0, 0, 0, 0]:
        part += list((v & M32).to_bytes(4, 'big'))
    w = [0, 1, 0, 2, 0, 3]
    return s32(_wsum(p) + _wsum(r[:9]) * 3 + _wsum(part) * 5 + _wsum(w) * 7
               + 12 * 1000)


TESTS['exec_builtin.c'] = _builtin_tests()


# library opens expected after a file's calls (lazy bases: at most once)
LIBSTAT = {'exec_float.c': {'mathieeedoubbas.library': 1,
                            'mathieeedoubtrans.library': 1,
                            'mathieeesingbas.library': 1}}

SEQUENCES = {
    'exec_longlong.c': [
        # store an int into a global long long, read it back
        [('t_store', ['i'], None), ('t_load', [], 'll')],
    ],
}


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.stderr.write(' '.join(cmd) + '\n' + r.stdout + r.stderr)
        raise SystemExit('command failed')
    return r


def build(cfile, cpu, ccflags):
    os.makedirs(OUT, exist_ok=True)
    base = os.path.splitext(os.path.basename(cfile))[0]
    tag = 'c%d' % cpu
    s = os.path.join(OUT, '%s.%s.s' % (base, tag))
    o = os.path.join(OUT, '%s.%s.o' % (base, tag))
    flags = list(ccflags)
    if cpu >= 68020:
        flags.append('-cpu=68020')
    run([os.path.join(ROOT, 'AC'), '-q', '-c',
         '-I' + os.path.join(ROOT, 'src', 'include')] + flags + ['-o', s, cfile])
    # AC's -cpu=68020 output starts with MACHINE 68020: no assembler switch
    r = run([os.path.join(TOOLS, 'A68k'), '-q0', '-o' + o, s])
    if 'error' in (r.stdout + r.stderr).lower() and 'no errors' not in (r.stdout + r.stderr).lower():
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit('assembly failed: ' + s)
    return o


IEEE_UNITS = ('ac_ieeedb', 'ac_ieeefd', 'ac_ieeesb', 'ac_ieeedt', 'ac_string', 'ac_cswitch')


def crt_objects():
    """CRT objects and crt/ac_ieee.lib (concatenated units, searched)."""
    os.makedirs(OUT, exist_ok=True)
    objs = []
    for name in ('ac_lmath', 'ac_llmath') + IEEE_UNITS:
        s = os.path.join(ROOT, 'src', 'crt', name + '.s')
        o = os.path.join(OUT, name + '.o')
        run([os.path.join(TOOLS, 'A68k'), '-q0', '-o' + o, s])
        objs.append(o)
    # the C part of ac_ieee.lib, built with ac like the Amiga CRT
    for name in ('ac_ieeec', 'ac_complex'):
        s = os.path.join(OUT, name + '.s')
        o = os.path.join(OUT, name + '.o')
        run([os.path.join(ROOT, 'AC'), '-q', '-c',
             '-I' + os.path.join(ROOT, 'src', 'include'), '-o', s,
             os.path.join(ROOT, 'src', 'crt', name + '.c')])
        run([os.path.join(TOOLS, 'A68k'), '-q0', '-o' + o, s])
        objs.append(o)
    # atexit/exit stand-ins (the real ones are in ac_crt.c)
    s = os.path.join(ROOT, 'src', 'unittest', 'exec', 'exec_support.s')
    o = os.path.join(OUT, 'exec_support.o')
    run([os.path.join(TOOLS, 'A68k'), '-q0', '-o' + o, s])
    objs.append(o)
    # m68krun AllocVec/FreeVec trampolines (separate from memcpy)
    s = os.path.join(ROOT, 'src', 'unittest', 'exec', 'emu_alloc.s')
    o = os.path.join(OUT, 'emu_alloc.o')
    run([os.path.join(TOOLS, 'A68k'), '-q0', '-o' + o, s])
    objs.append(o)
    lib = os.path.join(OUT, 'ac_ieee.lib')
    with open(lib, 'wb') as f:
        for name in IEEE_UNITS + ('ac_ieeec', 'ac_complex'):
            with open(os.path.join(OUT, name + '.o'), 'rb') as g:
                f.write(g.read())
    return objs, lib


class Session:
    def __init__(self, objs, cpu, a4=False):
        # a4: -data=near code; m68krun sets A4 to _LinkerDB for each call
        self.cmd = [os.path.join(TOOLS, 'm68krun'), '-c', str(cpu)] + (['-a4'] if a4 else []) + objs

    def batch(self, lines):
        r = subprocess.run(self.cmd, input='\n'.join(lines) + '\n',
                           capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit('m68krun failed:\n' + r.stderr)
        return r.stdout.splitlines()


def parse_ok(line):
    f = dict(kv.split('=') for kv in line.split()[1:])
    return int(f['d0'], 16), int(f['d1'], 16), int(f['cycles']), f['regs'], f['sp']


_ARR8 = [0, 0, 3, 4, 0, 0, 7, 0]


def _llcond(x, y):
    a = ((1 << 5) | (1 << 20)) if x & 1 else ((1 << 3) | 1)
    b = (1 << 40) if y & 1 else ((1 << 2) | (1 << 30))
    m = ((1 << 4) | (1 << 9)) if x & 2 else 2
    return (a & 0xffffffff) + (a >> 32) * 1000 + (b >> 32) * 7 + (b & 0xffff) + m

def _sw_default_first(x, y):
    """exec_scope.c t_sw_default_first: default above case 0/1."""
    k = x & 3
    if k == 2:
        return 7
    r = 100 if k == 3 else 0
    return s32(r + 10 + y)


def _assign_cmp(x, y):
    def sx(v, n):
        h = 1 << (n - 1)
        return ((v & (2 * h - 1)) ^ h) - h
    r = 0
    for i in range(8):
        r += 1
        if i == 7 or (x >> i) & 0xFF == 0:
            break
    for d in (sx(x, 16) == sx(y, 16), sx(x, 16) > 5, x & 0xFFFF > y & 0xFFFF,
              x & 0xFFFF == 65535, x & 0xFF == 200, x & 0xFF < y,
              sx(x, 8) < 0, True, sx(y, 16) + 1):
        r = r * 3 + int(d)
    if y & 0xFFFF == 0:
        r += 1
    return s32(r * 3 + (x & 0xFF) + sx(x, 8) + 2 * 0x1234)


def _slot_mk(x):
    return (s32(x), s32(x * 3), s32(x + 7), s32(-x))


def _slot_sum(s):
    return s32(s[0] + s[1] * 2 + s[2] * 5 + s[3] * 11)


def _slot_arr(a):
    r = 0
    for v in a:
        r = s32(r * 3 + v)
    return r


def _slot_blocks(x, y):
    outer = s32(x * 5 + y)
    r = _slot_arr([x, y, s32(x + y), outer])
    keep = s32(y * 7)
    r = s32(r + _slot_arr([keep, outer]))
    r = s32(r + _slot_arr([y, x, 1, 2, 3, keep]) + keep)
    return s32(r + outer)


def _slot_sret(x, y):
    keep = _slot_mk(x)
    r = _slot_sum(_slot_mk(y))
    r = s32(r + _slot_sum(_slot_mk(s32(x + 1))) + _slot_sum(_slot_mk(s32(y - 1))))
    r = s32(r + _slot_sum(keep))
    t = _slot_mk(s32(y * 2))
    r = s32(r + _slot_sum(t) + _slot_sum(_slot_mk(s32(t[0] + keep[1]))))
    return s32(r + keep[0] + keep[3])


def _slot_switch(x, y):
    r = 0
    for i in range(4):
        k = (x + i) & 3
        if k == 0:
            r = s32(r + _slot_sum(_slot_mk(s32(y + i))))
        elif k == 1:
            r = s32(r + _slot_arr([i, y, x]))
        elif k == 2:
            r = s32(r + _slot_arr([x, y, i]))
        else:
            r = s32(r + _slot_sum(_slot_mk(i)) - _slot_sum(_slot_mk(y)))
    return r


def _rn(vals):
    r = 0
    for v in vals:
        r = r * 3 + v
    return s32(r)


def _rn_sx(v, n):
    h = 1 << (n - 1)
    return ((v & (2 * h - 1)) ^ h) - h


def _rn_swap(x):
    return ((x >> 8) & 0xFF) | ((x << 8) & 0xFF00)


def _ret_narrow(x, y):
    """exec_scope.c t_ret_narrow: static (inlined) char/short returns."""
    return _rn([_rn_swap(x), _rn_sx(x + 1, 16), (y * 3) & 0xFF, _rn_sx(x << 1, 8),
                y & 0xFFFF, x & 0xFFFF, max(x, y) & 0xFFFF, _rn_sx(x, 16)])


def _ret_narrowx(x, y):
    """exec_scope.c t_ret_narrowx: the same through extern functions."""
    return _rn([_rn_swap(x), _rn_sx(y * 5, 16), ~x & 0xFF, _rn_sx(y - 7, 8)])


def _fl_fill(x):
    x = u32(x)
    a = [(i * 7 + (x >> 8)) & 0xFF for i in range(80)]
    lo = [s32(x + i * 40503) for i in range(16)]
    sh = [((x ^ (i * 773)) & 0xFFFF ^ 0x8000) - 0x8000 for i in range(16)]
    return a, list(a), lo, sh


def _fl_match(x, y):
    n, lim, i = x & 63, y & 63, 0
    while True:
        for _ in range(4):
            i += 1
            if i == n:
                return i * 101
        if i >= lim:
            return i * 101


def _fl_match1(x, y):
    i = 1
    while i != x & 63 and i < y & 63:
        i += 1
    return i


def _fl_crc(x, y):
    c, a = u32(x), _fl_fill(y)[0]
    for i in range((y & 31) + 8):
        k = (c ^ a[i]) & 0xFF
        c = (k * 0x01010101 ^ (k << 13) ^ (k * k)) & 0xFFFFFFFF ^ (c >> 8)
    return s32(c)


def _fl_cmp(x, y):
    def sx(v, b):
        return ((v & ((1 << b) - 1)) ^ (1 << (b - 1))) - (1 << (b - 1))
    r = 0
    for a, b in ((sx(x, 32), sx(y, 32)), (sx(y, 32), sx(x, 32)),
                 (u32(x), u32(y)), (u32(y), u32(x)),
                 (sx(x, 16), sx(y, 16)), (y & 0xFFFF, x & 0xFFFF),
                 (sx(x, 8), sx(y, 8)), (y & 0xFF, x & 0xFF)):
        r = r * 3 + (a < b)
        r ^= 2 * (a <= b)
        r += 4 * (a > b)
        r ^= 8 * (a >= b)
        r += 16 * (a == b)
        r ^= 32 * (a != b)
    return s32(r)


def _fl_bits(x, y):
    v, n = u32(x), y & 31
    r = (v >> n & 1) | (v >> 18 & 1) << 1 | (v >> 31) << 2
    r |= (not v & 0x80) << 3 | (v >> 15 & 1) << 4 | (not v & 32) << 5
    r |= 1 << (n & 7) << 8
    v |= 1 << n
    r ^= v & ((1 << n) - 1)
    r = u32(r - v)
    if s32(-v) < 0:
        r ^= 0x1000
    return s32(r)


def _fl_index(x, y):
    _, _, lo, sh = _fl_fill(x)
    i = y & 7
    r = lo[i] + lo[i + 3]
    for v in (lo[i + 2], sh[i], sh[i + 1], sh[i + 5], sh[i + 4], lo[15], lo[14]):
        r = r * 5 + v
    return s32(r + 14 + i + 4)


def _fl_overlap(x, y):
    a = _fl_fill(x)[0]
    n, dist, r = (y & 31) + 3, (x & 7) + 1, 0
    for i in range(n):
        a[dist + i] = a[i]
    for i in range(48):
        r = r * 3 + a[i]
    return s32(r + dist + n)


def _fl_leaf(x, y):
    a, b, lo, sh = _fl_fill(x)
    r = 0
    for i in range((y & 15) + 1):
        a[i] ^= b[9 + i]
        r += u32(lo[i]) ^ u32(lo[15 - i])
        r += sh[i] - sh[15 - i]
        r = r * 3 + a[i]
    return s32(r)


def _fl_deadpop(x, y):
    def quo(a, b):
        return abs(a) // b * (1 if a >= 0 else -1)
    a = s32((x + y) << int(x >= 1))
    b = s32(a - x)
    c = s32(b ^ quo(y, (x & 255) | 1))
    for d in range(3):
        m = (c & 7) | 1
        n = d - 65536
        b = s32(b + n - quo(n, m) * m)
        c = s32(c - b)
    return s32(a + b * 3 + c * 5)


def _fl_testint(x, y):
    u = 255 if y & 1 else x & 255
    return 31 + 64 * (u != 0) + 128 * (u != 255)


def _fl_fcallcmp(x, y):
    a, b = x >> 12, y >> 12
    p, q = (a if a & 1 else b), (b if b & 1 else a)
    return ((a < b) + 2 * (a >= b) + 4 * (a > b) + 8 * (p <= q)
            + 16 * (p > b * 0.5) + 32 * (p < q) + 64 * (a & 3 != 0)
            + 128 * (a == b) + 256 * (a & 1)
            + 512 * ((a if b & 1 else b) != 0)
            + 1024 * ((a if a & 1 else b) != 0))


# they check themselves: 0 when right
TESTS['exec_keep.c'] = {
    't_k_insert': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_long': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_byte': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_struct': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_halves': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_steps': (['i', 'i'], 'i', lambda x, y: 0),
    't_k_moves': (['i', 'i'], 'i', lambda x, y: 0),
}

TESTS['exec_keepu.c'] = {
    't_k_union': (['i', 'i'], 'i', lambda x, y: 0),
}

TESTS['exec_flow.c'] = {
    't_fl_constshr': (['i', 'i'], 'i', lambda x, y: s32((x ^ y) + 16)),
    't_fl_fcallcmp': (['i', 'i'], 'i', _fl_fcallcmp),
    't_fl_testint': (['i', 'i'], 'i', _fl_testint),
    't_fl_deadpop': (['i', 'i'], 'i', _fl_deadpop),
    't_fl_match': (['i', 'i'], 'i', _fl_match),
    't_fl_match1': (['i', 'i'], 'i', _fl_match1),
    't_fl_crc': (['i', 'i'], 'i', _fl_crc),
    't_fl_cmp': (['i', 'i'], 'i', _fl_cmp),
    't_fl_bits': (['i', 'i'], 'i', _fl_bits),
    't_fl_index': (['i', 'i'], 'i', _fl_index),
    't_fl_overlap': (['i', 'i'], 'i', _fl_overlap),
    't_fl_leaf': (['i', 'i'], 'i', _fl_leaf),
}


def _ret_bool(x, y):
    """exec_scope.c t_ret_bool: float and double returned as _Bool."""
    a, b = int(x & 0xFFFF != 0), int(y & 0xFFFF != 0)
    return a * 9 + b * 18 + int(x != 0) * 4 + 64


TESTS['exec_scope.c'] = {
    't_ret_bool': (['i', 'i'], 'i', _ret_bool),
    't_ret_narrow': (['i', 'i'], 'i', _ret_narrow),
    't_ret_narrowx': (['i', 'i'], 'i', _ret_narrowx),
    't_assign_cmp': (['i', 'i'], 'i', _assign_cmp),
    't_assign_cmpw': (['i', 'i'], 'i',
                      lambda x, y: s32((((1 * 3 + 1) * 3 + int(x & 0xFF == 200)) * 3 + 1) * 3
                                       + (x & 0xFF) - 56 + 1)),
    't_label_block': (['i', 'i'], 'i', _label_block),
    't_logic_widen': (['i', 'i'], 'i', _logic_widen),
    't_narrow_widen': (['i', 'i'], 'i', _narrow_widen),
    't_td_local': (['i', 'i'], 'i', lambda x, y: s32(x * 3 + y)),
    't_td_param': (['i', 'i'], 'i', lambda x, y: s32(x - y)),
    't_td_list': (['i', 'i'], 'i', lambda x, y: s32(x + y * 2 + 1)),
    't_td_block': (['i', 'i'], 'i', lambda x, y: s32(x + y + 2)),
    't_sw_default_first': (['i', 'i'], 'i', _sw_default_first),
    't_slot_blocks': (['i', 'i'], 'i', _slot_blocks),
    't_slot_sret': (['i', 'i'], 'i', _slot_sret),
    't_slot_switch': (['i', 'i'], 'i', _slot_switch),
}


def _big_steps(x, y):
    for _ in range(2048):
        x = s32(x * 5 + y)
        y = s32(y ^ s32((x >> 3) + 0x12345))
    return x, y


def _far_branch(x, y):
    """exec_bigfn.c t_far_branch."""
    i = again = 0
    while True:
        while i < 2:
            i += 1
            if x & 1 == 0:
                x, y = _big_steps(x, y)
            else:
                x = s32(x + 1)
            if y & 4:
                continue
            y = s32(y + 7)
        if again:
            return s32(x ^ y)
        again = i = 1


def _far_fbranch(x, y):
    """exec_bigfn.c t_far_fbranch."""
    if x < y:
        x, y = _big_steps(x, y)
    return s32(x - y)


def _far_loop(x, y):
    """exec_bigfn.c t_far_loop."""
    for _ in range(3):
        x, y = _big_steps(x, y)
    return s32(x + y)


def _struct_copy(x, y):
    """exec_bigfn.c t_struct_copy."""
    r = (x - y) + (x + y) * 3 + y * 5 + x * 7
    for v in ([x + i for i in range(6)] + [(y + i) & 255 for i in range(3)]
              + [y - i for i in range(7)]):
        r = r * 3 + v
    return s32(r + 77 + 99)


TESTS['exec_bigfn.c'] = {
    't_far_branch': (['i', 'i'], 'i', _far_branch),
    't_far_fbranch': (['i', 'i'], 'i', _far_fbranch),
    't_far_loop': (['i', 'i'], 'i', _far_loop),
    't_struct_copy': (['i', 'i'], 'i', _struct_copy),
}


TESTS['exec_init.c'] = {
    't_desig': (['i', 'i'], 'i',
                lambda x, y: s32(0 + 5 * 3 + 0 + ord('i') + 0 + 0
                                 + ord('x') + 0 + 7 * 5 + ord('q') + 1 + 2 * 7 + 0
                                 + 0 + 0 + 9 * 11 + 0
                                 + _ARR8[x & 7] * 13 + _ARR8[y & 2] + 24 + 8)),
    't_union': (['i', 'i'], 'i',
                lambda x, y: s32([1, 2, 0, 0][x & 3] * 100 + [1, 2, 0, 0][y & 3] + 1000
                                 + b'abc'[x & 1] + ord('o') + b'hello'[y & 3])),
    't_pp': (['i', 'i'], 'i', lambda x, y: s32(x + y * 2 + 3 + y + x * 2 + 5)),
    't_llcond': (['i', 'i'], 'i', lambda x, y: s32(_llcond(x, y))),
    't_addrderef': (['i', 'i'], 'i',
                    lambda x, y: s32(4 * (x + 3 + (y & 0x7fff)))),
    't_autoarr': (['i', 'i'], 'i',
                  lambda x, y: s32([ord('n'), ord('h')][x & 1] + ord('n') + (3 + 10 + 3) + 12 + 9
                                   + [97, 98][y & 1] + 99 + [11, 22, 33, 44][x & 3] + x * 7 + y * 13
                                   + 24 + 16)),
}


def _llswitch(x, y):
    m = x & ((1 << 13) | (1 << 22))
    a = {1 << 13: 1, 1 << 22: 2, (1 << 13) | (1 << 22): 3}.get(m, 4)
    b = {-1: 10, -7: 70, 5: 5, 0x7fffffff: 99}.get(y, 0)
    w = ((x & 1) << 32) | (y & 15)
    c = {0x100000003: 100, 0x100000007: 200, 0x100000009: 300}.get(w, 400)
    return a + b + c


def _fnparam(x, y):
    a, b = x & 0xff, y & 0xff
    return (a + b) * 10 + 1 + (a * b) * 10 + (a + b) + (b + 1)


TESTS['exec_init.c']['t_fnparam'] = (['i', 'i'], 'i', lambda x, y: s32(_fnparam(x, y)))
def _mulspill(x, y):
    M = 0xffffffff
    A = [x & M, y & M, (x ^ y) & M]
    B = [(y * 7 + 1) & M, 3, x & M]
    N = [11, 13, 17]
    Tb = [(i * 0x01010101) & M for i in range(8)]
    mm = (y | 1) & M
    acc = 0
    for i in range(3):
        u0 = A[i]
        u1 = ((Tb[i] + u0 * B[0]) * mm) & M
        acc += Tb[i] + 5 * 3 + B[2] * 5 + u0
        acc += Tb[i] + 5 * 3 + N[2] * 5 + u1
    return acc & M


TESTS['exec_init.c']['t_mulspill'] = (['i', 'i'], 'i', lambda x, y: s32(_mulspill(x, y)))
TESTS['exec_init.c']['t_llswitch'] = (['i', 'i'], 'i', lambda x, y: s32(_llswitch(x, y)))


def _mul64(x, y):
    M = 0xffffffff
    s = [x & M, y & M, (x ^ y) & M, M]
    d = [(i * 0x9E3779B9) & M for i in range(4)]
    b = y & M
    c = 0
    for i in range(4):
        t = s[i] * b + c + d[i]
        d[i] = t & M
        c = t >> 32
    h = c
    for i in range(4):
        h = (h * 31 + d[i]) & M
    u = (x & M) * 0xDEADBEEF
    h = (h * 31 + (u >> 32) + (u & M)) & M
    v = (x * y) & 0xffffffffffffffff
    h = (h * 31 + (v >> 32)) & M
    h = (h * 31 + (v & M)) & M
    return h


TESTS['exec_init.c']['t_mul64'] = (['i', 'i'], 'i', lambda x, y: s32(_mul64(x, y)))


def _inline(x, y):
    M = 0xffffffff

    def tw(a, b):
        a = s32(a * 3 + b)
        b = s32(a - b)
        return s32(a ^ s32(b << 2))

    def bl(v):
        v &= M
        t = ((-v) | -(v >> 1)) & M
        return M if t >> 31 else 0

    def cif(c, a, b):
        return ((c & a) | (~c & M & b)) & M

    arr = [x, y, s32(x - y), 5]
    k = 1
    h = k
    h = s32(h * 31 + tw(x, y))
    h = s32(h * 31 + y - 7)
    k += 2
    h = s32(h * 31 + k)
    m = bl(x)
    h = s32(h * 31 + s32(cif(m, y & M, 0x12345678)))
    h = s32(h * 31 + s32(cif(bl(0), 1, 2)))
    g = 3
    g += x
    a = g
    g += 1
    h = s32(h * 31 + a + g)
    for i in range(3):
        h = s32(h * 31 + s32(arr[i] + arr[i + 1]))
    h = s32(h * 31 + tw(arr[1], tw(x, 2)))
    return h


TESTS['exec_init.c']['t_inline'] = (['i', 'i'], 'i', lambda x, y: _inline(x, y))


def _wordarg(x, y):
    M = 0xffffffff

    def s16(v):
        v &= 0xffff
        return v - 0x10000 if v & 0x8000 else v

    def s8(v):
        v &= 0xff
        return v - 0x100 if v & 0x80 else v

    def take(v, w):
        return s32(((v & M) * 3 + (w & M)) & M)

    a, b, c, d, e, f = x & 0xffff, y & 0xffff, s16(x), s16(y), x & 0xff, s8(y)
    h = take(a + b, c + d)
    h = s32(h * 31 + take(a - b, c * 2))
    h = s32(h * 31 + take(a | b, d - c))
    h = s32(h * 31 + take(e + f, f - e))
    return h


TESTS['exec_init.c']['t_wordarg'] = (['i', 'i'], 'i', lambda x, y: _wordarg(x, y))


def _strnul(x):
    h = 6 * 1000 + 6 * 100 + 5 * 10
    for b in b'\x2b\x81\x04\x00\x22\x00':
        h = s32(h * 31 + b)
    for b in b'a\x00b\x00\x00\x00\x00\x00':
        h = s32(h * 31 + b)
    for b in b'x\x00yz\x00':
        h = s32(h * 31 + b)
    return s32(h + x)


TESTS['exec_init.c']['t_strnul'] = (['i'], 'i', lambda x: _strnul(x))


def _inlchain(x, y):
    M = 0xffffffff

    def mask(v):
        v &= M
        t = ((-v) & M) | ((-(v >> 1)) & M)
        return M if t >> 31 else 0

    def twice(a, b):
        a &= M
        b &= M
        t = (a + b) & M
        t = (t * 3) & M
        t ^= a
        a = (b - t) & M
        return (a + t) & M

    h = mask(x) & 0x12345678
    h = (h * 31 + mask(0)) & M
    h = (h * 31 + twice(x, y)) & M
    h = (h * 31 + twice(mask(y), x)) & M
    return s32(h)


TESTS['exec_init.c']['t_inlchain'] = (['i', 'i'], 'i', lambda x, y: _inlchain(x, y))


def _regalias(x, y):
    M = 0xffffffff
    a = (x * 5 + y) & M
    a = (a + 1) & M
    acc = (s32(a) * 3 + y) & M
    hi = (x >> 16) & 0xffff
    r = hi - 0x10000 if hi & 0x8000 else hi
    ul = (7 << 16) | (x & 0xffff)
    acc = (s32(acc) * 31 + r + s32(ul)) & M
    d = y & 15
    for i in range(6):
        if (i + y) & 1:
            r = 90
        else:
            r = (s32(x) >> 3) + i
        acc = (s32(acc) * 7 + r + d) & M
        r = r + d
        acc ^= (r & M)
    ba = ((x & 15) + 1) & 15
    acc = (s32(acc) * 3 + ba * 1000 + (y & 0xfff)) & M
    acc = (acc + 3 + x) & M
    return s32(acc)


TESTS['exec_init.c']['t_regalias'] = (['i', 'i'], 'i', lambda x, y: _regalias(x, y))


def _scaledidx(x, y):
    M = 0xffffffff

    def s16(v):
        v &= 0xffff
        return v - 0x10000 if v & 0x8000 else v

    def s64(v):
        v &= (1 << 64) - 1
        return v - (1 << 64) if v >> 63 else v

    L = [s32(x + i) for i in range(16)]
    W = [s16(y - i) for i in range(16)]
    B = [(x + i * 3) & 0xff for i in range(32)]
    Q = [s64((s32(x) << 20) + i) for i in range(8)]
    PA = [s32(y ^ i) for i in range(8)]
    PC = [s16(x + i) for i in range(8)]
    j = (y & 7) + 4
    acc = 0
    for i in range(8):
        acc = s32(acc * 3 + L[i] + W[i + 1] + W[j])
        acc = s32(acc * 5 + s32(Q[i] >> 16) + s32(Q[i]))
        acc = s32(acc * 7 + PA[i] + PC[i] - i)
        acc = s32(acc + L[8 - i] + L[8 + i - 4] + B[16 - i] + B[i * 2])
    return acc


TESTS['exec_init.c']['t_scaledidx'] = (['i', 'i'], 'i', lambda x, y: _scaledidx(x, y))


def _carry(x, y):
    M = 0xffffffff
    ux, uy = x & M, y & M
    d = [(ux * (i + 1) + uy) & M for i in range(8)]
    s = [(uy * 2654435761 + i) & M for i in range(8)]
    b = ux | 1
    c = 0
    for i in range(8):
        r = s[i] * b
        r0 = r & M
        r1 = r >> 32
        r0 = (r0 + c) & M
        r1 += r0 < c
        r0n = (r0 + d[i]) & M
        r1 += r0n < d[i]
        c = r1 & M
        d[i] = r0n
    h = c
    for i in range(8):
        h = (h * 31 + d[i]) & M
    v = (h + uy) & M
    h = (v + (ux < uy) + (s32(x) < s32(y)) * 2 + (x == y) * 4 + (ux >= 7) * 8) & M
    return s32(h)


TESTS['exec_init.c']['t_carry'] = (['i', 'i'], 'i', lambda x, y: _carry(x, y))


def _shiftk(x, y):
    M = 0xffffffff
    u = x & M
    sx = s32(x)
    h = u >> 16
    for v in (u >> 17, u >> 24, u >> 31, sx >> 16, sx >> 20, sx >> 24, sx >> 31,
              u << 16, u << 20, u << 24):
        h = (h * 3 + v) & M
    if u >> 31:
        h += 7
    if (sx >> 16) < 0:
        h += 11
    if (u << 16) & M == 0:
        h += 13
    if u >> 24 == 0:
        h += 17
    if sx >> 31 == 0:
        h += 19
    h &= M
    for v in ((u >> 8) & 0xff, (u >> 24) & 0xff, (u >> 20) & 0xfff, u,
              (u >> 3) & 0xffff, y & 0x7f):
        h = (h * 3 + v) & M
    return s32(h + (y & M))


TESTS['exec_init.c']['t_shiftk'] = (['i', 'i'], 'i', lambda x, y: _shiftk(x, y))


def _frmem(x, y):
    M = 0xffffffff
    def s16(v):
        v &= 0xffff
        return v - 0x10000 if v & 0x8000 else v
    ux, uy = x & M, y & M
    sx, sy = s32(x), s32(y)
    r = s16(uy >> 16) + (uy & 0xff)
    ul = (uy & 0x00ffffff) | ((ux & 0xff) << 24)
    r = s32(r * 3 + s32(ul))
    w = [s32(ux ^ uy), 99, s32(sy - sx)]
    tw = [w[0], sx, w[2]]
    r = s32(r * 3 + tw[1] + s16(ul))
    def fsum(a, l, ww):
        return s32(a * 7 + s32(l) * 5 + ww[0] * 3 + ww[2])
    t = fsum(sx, ul, tw)
    s_ = fsum(r, ul, w)
    r = s32(r * 3 + s_)
    r = s32(r * 3 + t)
    return r


TESTS['exec_init.c']['t_frmem'] = (['i', 'i'], 'i', lambda x, y: _frmem(x, y))


def _postdec(x, y):
    M = 0xffffffff
    sx, sy = s32(x), s32(y)
    buf = [s32(sx * (i + 1) + sy) for i in range(8)]
    acc = 0
    n = x & 7
    while n:
        n -= 1
        acc = s32(acc * 3 + buf[1])
        acc = s32(acc * 3 + buf[0])
    n = M
    r = s32(acc + s32(n))
    m = y & 3
    while m:
        m -= 1
        r = s32(r * 5 + m)
    m = M
    r = s32(r * 7 + s32(m))
    i = y & 3
    while i:
        i -= 1
        r = s32(r + i)
    i = -1
    r = s32(r * 3 + buf[5] + i)
    return r


TESTS['exec_init.c']['t_postdec'] = (['i', 'i'], 'i', lambda x, y: _postdec(x, y))


def _sx_sparse(v):
    return {-2147483648: 11, -100: 12, -1: 13, 0: 14, 3: 15, 4: 16, 5: 16,
            1000: 17, 2147483647: 18}.get(v, 19)


def _sx_dense(v):
    if v == -3: return 1
    if v == -2: return 2 + 3
    if v == -1: return 3
    return {0: 4, 2: 5, 3: 6, 4: 7}.get(v, 8)


def _cmod(a, b):
    return a - b * cdiv(a, b)


def _switchx(x, y):
    r = s32(_sx_sparse(x) + _sx_sparse(_cmod(x, 11) - 5) * 3
            + _sx_sparse(1000 if _cmod(y, 2) == 0 else -100) * 5)
    r = s32(r * 7 + _sx_dense(_cmod(x, 9) - 4) + _sx_dense((y & 7) - 3) * 11)
    r = s32(r * 3 + {7: 1, 8: 2, 9: 3}.get((x & 7) + 5, 4))
    buf = [ord('a')] * 12
    for i in range(x & 7):
        buf[i] = ord('z')
    for i in range(max(0, _cmod(y, 3) - 1)):
        buf[9 + i] = ord('q')
    for c in buf:
        r = s32(r * 3 + c)
    a = [s16((x >> i) | 1) for i in range(6)]
    a[(y & 3) + 1] = 0
    b = [-1] * 5 + [77]
    n = 0
    while a[n]:
        b[n] = a[n]
        n += 1
    b[n] = 0
    r = s32(r * 5 + n)
    for v in b:
        r = s32(r * 3 + v)
    return r


def _r32(x):
    """x rounded to float, as each -fpstrict float operation does"""
    return bfloat(fbits(x))


def _fp1f(a, b, c):
    a, b, c = bfloat(a), bfloat(b), bfloat(c)
    try:
        num = _r32(_r32(a * a) + _r32(b * b))
        return fbits(_r32(num / _r32(_r32(c * c) + 1.0)))
    except OverflowError:       # a float step overflows: skip
        return None



TESTS['exec_float.c']['t_fp1f'] = (['f', 'f', 'f'], 'f', _fp1f,
    f_ok(lambda a, b, c: (a * a + b * b) / (c * c + 1.0)))
TESTS['exec_float.c']['t_fp1cmp'] = (['d', 'd'], 'i',
    lambda a, b: int((a * a + 1.0) / (b * b + 1.0) > (b * b + 2.0) / (a * a + 2.0)),
    d_finite(lambda a, b: a * a + b * b))
# each step as a 68881 rounds it (exact, to 64 bits, then to a double)
_fa = fpu_op(lambda a, b: a + b)
_fm = fpu_op(lambda a, b: a * b)
_fd = fpu_op(lambda a, b: a / b)


def _fp1sq(x):
    return _fd(_fa(_fm(x, x), 1.0), _fa(_fm(_fm(x, x), 0.5), 2.0))


def _fp1call(a, b):
    return _fa(_fm(_fa(_fm(a, a), 1.0), _fp1sq(b)),
               _fd(_fp1sq(a), _fa(_fm(b, b), 1.0)))


def _fp1d(a, b, c):
    return _fd(_fa(_fm(a, a), _fm(b, b)), _fa(_fm(c, c), 1.0))


TESTS['exec_float.c']['t_fp1d'] = (['d', 'd', 'd'], 'd', D(_fp1d), d_finite(_fp1d))
TESTS['exec_float.c']['t_fp1call'] = (['d', 'd'], 'd', D(_fp1call), d_finite(_fp1call))


TESTS['exec_init.c']['t_switchx'] = (['i', 'i'], 'i', lambda x, y: _switchx(x, y))


def _init_clear(x, y):
    """exec_init.c t_init_clear."""
    z = x & 3
    r = z if z >= 2 else 0
    if (y & 16) and (y & 1):
        r += 5
    if z:
        for i in range(8):
            j = 6 + (i & 1) - (i & 6)
            i1 = ((x & M32) >> (4 * i)) & 15
            js = ((x & M32) >> (4 * j)) & 15
            if i1 == 1 and js != 2:
                r += 16
            r = r * 3 + (((x & M32) >> (16 + 4 * (i & 1))) & 15) + i1
    return s32(r + 16)


TESTS['exec_init.c']['t_init_clear'] = (['i', 'i'], 'i', lambda x, y: _init_clear(x, y))


AMIGA_KIND = {None: 0, 'i': 1, 'u': 1, 'f': 1, 'll': 2, 'ull': 2, 'd': 2, 'da': 3,
              'fa': 4}


def amiga_want(rkind, want):
    if rkind is None:
        return 0, 0
    if rkind in ('ll', 'ull'):
        v = want & ((1 << 64) - 1)
        return v >> 32, v & M32
    if rkind in ('d', 'da'):
        return want >> 32, want & M32
    return want & M32, 0


def emit_amiga_driver(outdir, cfile, lines, meta):
    """Write <base>_drv.c: every call of this run with its expected result.

    Each call is one record in a flat table: header (function index << 16 |
    kind << 8 | argument words), the argument words, then the expected D0
    and D1.  ac_xcall.s makes the call and checks callee-saved registers and
    the stack, like m68krun's regs=ok sp=ok."""
    base = os.path.splitext(cfile)[0]
    names = []
    index = {}
    chunks = [[]]                       # AC caps an initializer at 16384 items
    for line, (fname, rkind, v, want) in zip(lines, meta):
        parts = line.split()
        sym = parts[1][1:]
        if sym not in index:
            index[sym] = len(names)
            names.append(sym)
        argw = [int(x, 16) for x in parts[2:]]
        w0, w1 = amiga_want(rkind, want)
        k = rkind
        if FPU_LOOSE[0] and k in ('d', 'f'):
            k = k + 'a'
        kind = AMIGA_KIND[k]
        rec = [(index[sym] << 16) | (kind << 8) | len(argw)] + argw + [w0, w1]
        if len(chunks[-1]) + len(rec) > 8000:
            chunks.append([])
        chunks[-1] += rec
    out = ['/* generated by m68k_exec.py --emit-amiga: do not edit */',
           '#include "amiga_exec.h"', '']
    for n in names:
        out.append('extern long %s();' % n)
    out.append('')
    out.append('static const struct xfn fns[] = {')
    for n in names:
        out.append('    { (long (*)())%s, "%s" },' % (n, n))
    out.append('};')
    for c, words in enumerate(chunks):
        out.append('static const unsigned long calls%d[] = {' % c)
        for i in range(0, len(words), 6):
            out.append('    ' + ','.join('0x%xUL' % w for w in words[i:i + 6]) + ',')
        out.append('    0xffffffffUL };')
    out.append('static const unsigned long *const calls[] = {')
    out.append('    ' + ', '.join('calls%d' % c for c in range(len(chunks))) + ', 0 };')
    out.append('')
    out.append('int main(void)')
    out.append('{')
    out.append('    return xrun("%s", fns, %d, calls);' % (cfile, len(names)))
    out.append('}')
    with open(os.path.join(outdir, base + '_drv.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--cpu', type=int, default=68000)
    ap.add_argument('--random', type=int, default=60, help='random values per kind')
    ap.add_argument('--cycles', action='store_true', help='print cycle statistics')
    ap.add_argument('--only', help='run only functions containing this text')
    ap.add_argument('--file', help='run only this C file (e.g. exec_float.c)')
    ap.add_argument('--link', action='store_true',
                    help='link with alink (addsym) and run the load file')
    ap.add_argument('--emit-amiga', metavar='DIR',
                    help='write self-checking Amiga drivers (amiga_exec.py) instead of running')
    ap.add_argument('ccflags', nargs='*', help='extra AC flags')
    args = ap.parse_args()
    FPU_LOOSE[0] = '-math=68881' in args.ccflags and '-fpstrict' not in args.ccflags
    if args.emit_amiga:
        os.makedirs(args.emit_amiga, exist_ok=True)

    for tool in ('A68k', 'm68krun') + (('alink',) if args.link else ()):
        if not os.path.exists(os.path.join(TOOLS, tool)):
            raise SystemExit('missing build/host-tools/%s: run make host-tools' % tool)

    near = '-data=near' in args.ccflags
    if near and not args.link:
        raise SystemExit('-data=near needs --link (alink resolves the small-data relocations)')

    rnd = random.Random(12345)
    crt, ieee_lib = crt_objects()
    lib_objs = [o for o in crt if not any(o.endswith(u + '.o') for u in IEEE_UNITS + ('ac_ieeec',))]
    total_fail = 0
    total_calls = 0
    for cfile, funcs in TESTS.items():
        if args.file and args.file != cfile:
            continue
        obj = None if args.emit_amiga else \
            build(os.path.join(ROOT, 'src', 'unittest', 'exec', cfile), args.cpu, args.ccflags)
        if args.emit_amiga:
            sess = None
        elif args.link:
            exe = obj[:-2] + '.exe'
            run([os.path.join(TOOLS, 'alink'), 'from', obj] + lib_objs
                + ['library', ieee_lib, 'to', exe, 'addsym', 'quiet'])
            sess = Session([exe], args.cpu, near)
        else:
            sess = Session([obj] + crt, args.cpu)
        lines, meta = [], []
        for fname, spec in funcs.items():
            if args.only and args.only not in fname:
                continue
            kinds, rkind, ref = spec[:3]
            filt = spec[3] if len(spec) > 3 else None
            doms = [domain(k, rnd, args.random) for k in kinds]
            if not kinds:
                vecs = [()]
            elif len(kinds) == 1:
                vecs = [(v,) for v in doms[0]]
            else:
                vecs = [tuple(rnd.choice(d) for d in doms) for _ in range(400)]
                vecs += [tuple(d[i % len(d)] for d in doms) for i in range(len(doms[0]))]
            for v in vecs:
                if filt and not filt(v):
                    continue
                words = []
                for k, x in zip(kinds, v):
                    words += ARG[k](x)
                want = ref(*v)
                if want is None:
                    continue
                lines.append('call _%s %s' % (fname, ' '.join('0x%x' % w for w in words)))
                meta.append((fname, rkind, v, want))
        for seq in SEQUENCES.get(cfile, []):
            if args.only:
                break
            for x in domain('i', rnd, 10):
                for fname, kinds, rkind in seq:
                    words = ARG['i'](x) if kinds else []
                    lines.append('call _%s %s' % (fname, ' '.join('0x%x' % w for w in words)))
                    meta.append((fname, rkind, (x,), x if rkind else None))
        if args.emit_amiga:
            emit_amiga_driver(args.emit_amiga, cfile, lines, meta)
            total_calls += len(meta)
            continue
        if cfile in LIBSTAT and not args.only:
            lines.append('libstat')
        out = sess.batch(lines)
        if cfile in LIBSTAT and not args.only:
            stat = out.pop()
            opened = dict((kv.split('=')[0], int(kv.split('=')[1].split('/')[0]))
                          for kv in stat.split()[1:])
            want_libs = dict(LIBSTAT[cfile])
            if '-math=68881' in args.ccflags:
                # FPU code: float operations no longer open the single
                # precision library (ma.lib's double functions still do)
                want_libs['mathieeesingbas.library'] = 0
            for lib, n in want_libs.items():
                status = 'PASS' if opened.get(lib) == n else 'FAIL'
                print('%s: %-16s opened %d time(s), want %d'
                      % (status, lib.split('.')[0], opened.get(lib, -1), n))
                total_fail += status == 'FAIL'

        stats, fails = {}, {}
        for line, (fname, rkind, v, want) in zip(out, meta):
            total_calls += 1
            st = stats.setdefault(fname, [0, 0, 1 << 60, 0])
            if not line.startswith('ok'):
                fails.setdefault(fname, []).append('%s -> %s' % (v, line))
                continue
            d0, d1, cyc, regs, sp = parse_ok(line)
            st[0] += 1; st[1] += cyc; st[2] = min(st[2], cyc); st[3] = max(st[3], cyc)
            problems = []
            if regs != 'ok':
                problems.append('callee-saved registers clobbered')
            if sp != 'ok':
                problems.append('stack unbalanced')
            if rkind is not None:
                got = ret_value(rkind, d0, d1)
                if not same(rkind, got, want):
                    if rkind in ('d', 'da'):
                        problems.append('got %r want %r' % (bdouble(got), bdouble(want)))
                    elif rkind == 'f':
                        problems.append('got %r want %r' % (bfloat(got), bfloat(want)))
                    else:
                        problems.append('got %d want %d' % (got, want))
            if problems:
                fails.setdefault(fname, []).append('%s: %s' % (v, '; '.join(problems)))
        names = list(funcs) + sorted({m[0] for m in meta} - set(funcs))
        for fname in names:
            if fname not in stats and fname not in fails:
                continue
            f = fails.get(fname, [])
            st = stats.get(fname, [0, 0, 0, 0])
            ncalls = st[0] + sum(1 for x in f if '->' in x)
            status = 'PASS' if not f else 'FAIL'
            line = '%s: %-16s %5d calls' % (status, fname, ncalls)
            if args.cycles and st[0]:
                line += '   cycles min %6d avg %8.1f max %7d' % (st[2], st[1] / st[0], st[3])
            print(line)
            for msg in f[:3]:
                print('        ' + msg)
            if len(f) > 3:
                print('        ... %d more' % (len(f) - 3))
            total_fail += bool(f)
    print('%s: %d calls, %d failing functions (cpu %d)'
          % ('PASS' if not total_fail else 'FAIL', total_calls, total_fail, args.cpu))
    return 1 if total_fail else 0


if __name__ == '__main__':
    sys.exit(main())
