#!/usr/bin/env python3
"""names.py <engine log> <engine dll> : the functions behind numbers like "timer 0x4682e0" in the lines per minute."""
import bisect, re, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0] if "/" in __file__ else ".")
from prof_report import symbols
a, n = symbols(sys.argv[2])
t = open(sys.argv[1], errors="replace").read()
for x in sorted(set(re.findall(r"\b(timer|bh|fd|[a-z_]+) (0x[0-9a-f]{5,})", t))):
    v = int(x[1], 16); i = bisect.bisect_right(a, v) - 1
    print("NAME %s %s = %s" % (x[0], x[1], n[i] if i >= 0 and v - a[i] < 1 << 16 else "?"))
