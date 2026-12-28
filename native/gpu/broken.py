#!/usr/bin/env python3
"""broken.py <broken.txt> <engine dll> : the lines of gpu_runner about an error, with the names of the engine's functions."""
import bisect, re, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0] if "/" in __file__ else ".")
from prof_report import symbols
a, n = symbols(sys.argv[2])
def name(m):
    v = int(m.group(1), 16); i = bisect.bisect_right(a, v) - 1
    return m.group(0) + (" = %s+%x" % (n[i], v - a[i]) if i >= 0 else "")
for l in open(sys.argv[1], errors="replace"): print(re.sub(r"qemu_\w+\.dll\+([0-9a-f]+)", name, l.rstrip()))
