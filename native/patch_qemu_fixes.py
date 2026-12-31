#!/usr/bin/env python3
"""patch_qemu_fixes.py : the corrections of QEMU's long-term series (10.0.1 to 10.0.17) that matter for a PC, on top of 10.0.0.  The first
step of all, before the other patches.

qemu-fixes.diff has them: wrong results after shifts and rotations, instructions and prefixes that were read wrongly, the flags of the
old FPU, interrupts between CPUs, data on a disk when a part of a block is written, the IDE disk, the mouse and the text screen of the PC.
Left out: everything for other computers, and what changes how devices work for a system that is installed (graphics card, network, disks).
"""
import os
import re
import sys

ROOT = "qemu-src/"
HERE = os.path.dirname(os.path.abspath(__file__))

text = open(os.path.join(HERE, "qemu-fixes.diff"), encoding="utf-8").read().replace("\r\n", "\n")
files = re.split(r"(?m)^--- a/(.*)\n\+\+\+ b/.*\n", text)
total = 0
for name, body in zip(files[1::2], files[2::2]):
    s = open(ROOT + name, encoding="utf-8").read().split("\n")
    shift = 0
    for hunk in re.split(r"(?m)^(?=@@ )", body)[1:]:
        lines = hunk.split("\n")
        at = int(re.match(r"@@ -(\d+)", lines[0]).group(1)) - 1 + shift
        lines = lines[1:-1]
        old = [x[1:] for x in lines if x[:1] in (" ", "-", "")]
        new = [x[1:] for x in lines if x[:1] in (" ", "+", "")]
        # The place can be a few lines away
        place = [i for d in range(400) for i in {at - d, at + d} if i >= 0 and s[i:i + len(old)] == old]
        if not place:
            sys.exit("patch_qemu_fixes: %s: this does not fit:\n%s" % (name, hunk[:600]))
        i = place[0]
        s[i:i + len(old)] = new
        shift += i - at + len(new) - len(old)
        total += 1
    open(ROOT + name, "w", encoding="utf-8", newline="\n").write("\n".join(s))
print("patch_qemu_fixes: %d changes in %d files OK" % (total, len(files) // 2))
