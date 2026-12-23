#!/bin/sh
# build_host_tools.sh - host tools for make test-exec (scripts/m68k_exec.py)
#
#   A68k     the src/a68k assembler (a68k-amiga 4.x, the one AC targets),
#            built from a patched copy; the repository is not touched
#   m68krun  tools/m68krun: Amiga hunk loader + Musashi 680x0 core
#   alink    the TCC linker (src/alink), built from the tree as it is
#
# Usage: scripts/build_host_tools.sh OUTDIR A68K_SRC MUSASHI_DIR [CC [ALINK_SRC]]
#
# Older a68k-amiga checkouts get two patches in the copy (current ones
# have both fixes):
#   - '.name' labels stay global.  A68kEnh treated them as local labels
#     (renamed .name$line), which broke AC's runtime helpers (.lmuls,
#     .ldivs, .cswitch ...) even when XDEF/XREF'd: "Undefined Symbol".
#   - MAXFN 41 -> 256: longer paths overflowed the file-name buffers.
set -e

OUT=$1
A68K_SRC=$2
MUSASHI=$3
CC=${4:-cc}
ALINK_SRC=$5
HERE=$(cd "$(dirname "$0")/.." && pwd)

if [ -z "$OUT" ] || [ -z "$A68K_SRC" ] || [ -z "$MUSASHI" ]; then
    echo "usage: $0 OUTDIR A68K_SRC MUSASHI_DIR [CC]" >&2
    exit 2
fi
[ -f "$A68K_SRC/Symtab.c" ] || { echo "no A68k sources in $A68K_SRC" >&2; exit 1; }
[ -f "$MUSASHI/m68kcpu.c" ] || { echo "no Musashi sources in $MUSASHI" >&2; exit 1; }

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -rf "$OUT/a68k-src"
mkdir -p "$OUT/a68k-src"
cp "$A68K_SRC"/*.c "$A68K_SRC"/*.h "$OUT/a68k-src/"
# a68k-amiga has both fixes (Symtab.c DotGlobalDir, MAXFN 256); patch
# only older checkouts.
if ! grep -q DotGlobalDir "$OUT/a68k-src/Symtab.c"; then
    perl -pi -e "s/ && \(Label\[0\] != '\.'\)//; s/ \|\| \(label\[0\] == '\.'\)//g" \
        "$OUT/a68k-src/Symtab.c"
    if grep -q "== '\.'" "$OUT/a68k-src/Symtab.c"; then
        echo "build_host_tools: dot-label patch did not apply to Symtab.c" >&2
        exit 1
    fi
fi
perl -pi -e 's/^#define MAXFN\s+41\b/#define MAXFN     256/' "$OUT/a68k-src/A68kdef.h"
( cd "$OUT/a68k-src" && $CC -std=gnu89 -O1 -w -Wno-int-conversion \
    -Wno-incompatible-pointer-types -Wno-implicit-function-declaration \
    -Wno-implicit-int -o ../A68k *.c )

$CC -O2 -w -I"$MUSASHI" -I"$HERE/tools/m68krun" \
    -DMUSASHI_CNF='"m68krun_conf.h"' -o "$OUT/m68krun" \
    "$HERE/tools/m68krun/m68krun.c" "$MUSASHI/m68kcpu.c" "$MUSASHI/m68kops.c" \
    "$MUSASHI/m68kdasm.c" "$MUSASHI/softfloat/softfloat.c"
if [ -n "$ALINK_SRC" ]; then
    [ -f "$ALINK_SRC/alink.c" ] || { echo "no alink sources in $ALINK_SRC" >&2; exit 1; }
    ( cd "$ALINK_SRC" && $CC -std=gnu89 -O1 -w -o "$OUT/alink" \
        alink.c read.c sym.c section.c correct.c write.c mem.c io.c )
    echo "  ok host tools in $OUT (A68k, m68krun, alink)"
else
    echo "  ok host tools in $OUT (A68k, m68krun)"
fi
