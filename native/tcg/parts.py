#!/usr/bin/env python3
"""parts.py <qemu-src> (after waits.py): one more line per minute in the log for each thread that keeps a CPU busy: in which
libraries its time goes (the game itself, Direct3D, OpenGL, Linux ...).

See parts.c.inc.  The memory of the guest is only read.  UWP_NAMES=0 switches it off, together with the names."""
import os
import shutil
import sys

ROOT = sys.argv[1].rstrip("/") + "/"
HERE = os.path.dirname(os.path.abspath(__file__)) + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("parts.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("parts: %s OK" % path)


shutil.copy(HERE + "parts.c.inc", ROOT + "target/i386/tcg/system/parts.c.inc")
sub("target/i386/tcg/system/names.c.inc", [("""/* This CPU is busy: with what?  Called with the RCU lock. */
""", """static void cpu_part_add(CPUState *cs, int name, vaddr task);
static void cpu_part_lines(unsigned steps);

/* This CPU is busy: with what?  Called with the RCU lock. */
"""), ("""        cpu_task_names[i].n++;
""", """        cpu_task_names[i].n++;
        cpu_part_add(cs, i, task);
""")])
sub("target/i386/tcg/system/excp_helper.c", [("""                cpu_task_line("the programs", now.steps - names_from);
""", """                cpu_part_lines(now.steps - names_from);
                cpu_task_line("the programs", now.steps - names_from);
"""), ("""    cpu_task_line("last minute, the programs", now.steps - names_from);
""", """    cpu_part_lines(now.steps - names_from);
    cpu_task_line("last minute, the programs", now.steps - names_from);
"""), ("""#include "waits.c.inc"
""", """#include "waits.c.inc"
#include "parts.c.inc"
""")])
