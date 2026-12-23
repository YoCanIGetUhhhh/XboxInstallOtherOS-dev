#!/usr/bin/env python3
"""low.py <qemu-src> (after pin.py): temporary values go to RAX, RCX and RDX first: instructions with them are often a byte shorter."""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"
p = ROOT + "tcg/i386/tcg-target.c.inc"
s = open(p).read()
a = """    TCG_REG_R10,
    TCG_REG_R11,
    TCG_REG_R9,
    TCG_REG_R8,
    TCG_REG_RCX,
    TCG_REG_RDX,
    TCG_REG_RSI,
    TCG_REG_RDI,
    TCG_REG_RAX,
#else
"""
if s.count(a) != 1:
    sys.exit("low.py: found %d" % s.count(a))
s = s.replace(a, """    TCG_REG_RAX,
    TCG_REG_RCX,
    TCG_REG_RDX,
    TCG_REG_RSI,
    TCG_REG_RDI,
    TCG_REG_R8,
    TCG_REG_R9,
    TCG_REG_R10,
    TCG_REG_R11,
#else
""")
open(p, "w").write(s)
print("low: tcg/i386/tcg-target.c.inc OK")
