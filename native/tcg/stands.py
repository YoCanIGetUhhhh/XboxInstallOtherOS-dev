#!/usr/bin/env python3
"""stands.py <qemu-src> (after cores.py): why does the main thread of a game stand still?  One line per minute in the log.

See stands.c.inc.  Also: what the programs wait for (waits.c.inc) is written down not only before a frozen desktop is started again,
but also before Linux is switched off, if no new picture has come for some seconds: a game has quit, and its last picture stays.
"""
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
            sys.exit("stands.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("stands: %s OK" % path)


shutil.copy(HERE + "stands.c.inc", ROOT + "target/i386/tcg/system/stands.c.inc")
sub("target/i386/tcg/system/parts.c.inc", [("""static void cpu_part_add(CPUState *cs, int name, vaddr task)
{
""", """static vaddr cpu_stand_now[];

static void cpu_part_add(CPUState *cs, int name, vaddr task)
{
"""), ("""    unsigned h = (task >> 6) * 0x9e3779b1u;

""", """    unsigned h = (task >> 6) * 0x9e3779b1u;

    if (cs->cpu_index < 8 && strncmp(cpu_task_names[name].name, "swapper/", 8)) {
        cpu_stand_now[cs->cpu_index] = task;
    }
"""), ("""    rcu_read_unlock();
    memset(cpu_watch, 0, sizeof(cpu_watch));
""", """    cpu_stand_line(steps);
    rcu_read_unlock();
    memset(cpu_watch, 0, sizeof(cpu_watch));
""")])
sub("target/i386/tcg/system/names.c.inc", [("""static void cpu_part_lines(unsigned steps);
""", """static void cpu_part_lines(unsigned steps);
static void cpu_stand_look(void);
static vaddr cpu_stand_now[8];              /* the thread on each CPU at this look, 0: none; see stands.c.inc */
""")])
s = open(ROOT + "target/i386/tcg/system/parts.c.inc").read()
s = s.replace("static vaddr cpu_stand_now[];\n\n", "", 1)
a = "static void cpu_part_lines(unsigned steps)\n{\n"
if s.count(a) != 1:
    sys.exit("stands.py: cpu_part_lines")
s = s.replace(a, "static void cpu_stand_line(unsigned steps);\n\n" + a)
open(ROOT + "target/i386/tcg/system/parts.c.inc", "w").write(s)
sub("target/i386/tcg/system/excp_helper.c", [("""#include "parts.c.inc"
""", """#include "parts.c.inc"
#include "stands.c.inc"
"""), ("""                now.blocks += qatomic_read(&cs->time_blocks);
            }
""", """                now.blocks += qatomic_read(&cs->time_blocks);
            }
            cpu_stand_look();
            memset(cpu_stand_now, 0, sizeof(cpu_stand_now));
""")])
sub("ui/ui-hmp-cmds.c", [("""    if (uwp_waits && !strcmp(keys, "alt-sysrq-k")) {
""", """    if (uwp_waits && (!strcmp(keys, "alt-sysrq-k") || (!strcmp(keys, "alt-sysrq-s") && uwp_still()))) {
"""), ("""extern void (*uwp_waits)(void);

void hmp_sendkey(""", """extern void (*uwp_waits)(void);
bool uwp_still(void);       /* the last picture is some seconds old: target/i386/tcg/system/excp_helper.c */

void hmp_sendkey(""")])
s = open(ROOT + "target/i386/tcg/system/excp_helper.c").read()
a = "extern void (*uwp_waits)(void);\n\nvoid cpu_times_start(void)\n{\n"
if s.count(a) != 1:
    sys.exit("stands.py: cpu_times_start")
s = s.replace(a, """static int64_t cpu_picture_time;

bool uwp_still(void);
bool uwp_still(void)
{
    return cpu_picture_time && get_clock() - qatomic_read(&cpu_picture_time) > 3 * NANOSECONDS_PER_SECOND;
}

""" + a)
a = "        now.pictures = qatomic_read(&cpu_times_pictures);\n"
if s.count(a) != 1:
    sys.exit("stands.py: pictures")
s = s.replace(a, """        if (now.pictures != qatomic_read(&cpu_times_pictures)) {
            qatomic_set(&cpu_picture_time, get_clock());
        }
""" + a)
i = s.index("static void *cpu_times_thread(void *opaque)")
s = s[:i] + "static int64_t cpu_picture_time;            /* when the last picture came */\n\n" + s[i:]
open(ROOT + "target/i386/tcg/system/excp_helper.c", "w").write(s)
