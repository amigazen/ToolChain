#!/usr/bin/env python3
"""Assemble a test file and check each line marked "; =HEX".

Usage: check_listing.py [--a68k PATH] FILE.s ...

A68k writes a listing (-l); for every source line whose comment holds
"=HEX", the bytes the listing shows for that line must equal HEX.
Exit status 0 when every marked line matches.
"""
import os, re, subprocess, sys, tempfile

def main(argv):
    a68k = os.environ.get('A68K', 'A68k')
    if len(argv) > 2 and argv[1] == '--a68k':
        a68k, argv = argv[2], argv[:1] + argv[3:]
    bad = total = 0
    for path in argv[1:]:
        want = {}
        with open(path, encoding='latin-1') as f:
            for n, line in enumerate(f, 1):
                m = re.search(r';\s*=([0-9A-Fa-f]+)\s*$', line)
                if m:
                    want[n] = m.group(1).upper()
        with tempfile.TemporaryDirectory() as tmp:
            lst, obj = os.path.join(tmp, 'x.lst'), os.path.join(tmp, 'x.o')
            r = subprocess.run([a68k, '-q0', '-l' + lst, '-o' + obj, path],
                               capture_output=True, text=True)
            if r.returncode != 0:
                print(f'{path}: A68k failed\n{r.stdout}{r.stderr}')
                return 1
            got = {}
            with open(lst, encoding='latin-1') as f:
                for line in f:
                    m = re.match(r'^[0-9A-F]{6}  ((?:[0-9A-F]+ ?)+?)\s{2,}(\d+) ', line)
                    if m:
                        got[int(m.group(2))] = m.group(1).replace(' ', '')
        for n, hx in sorted(want.items()):
            total += 1
            if got.get(n) != hx:
                bad += 1
                print(f'{path}:{n}: expected {hx}, got {got.get(n)}')
    print(f'{total - bad}/{total} lines match')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main(sys.argv))
