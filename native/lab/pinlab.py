"""pinlab.py <qemu-src>: only for the lab: LAB_PIN=0,2,1,3 keeps virtual CPU n on the n-th CPU of this list."""
import sys
p = sys.argv[1].rstrip("/") + "/accel/tcg/tcg-accel-ops-mttcg.c"
s = open(p).read()
old = """    cpu->thread_id = qemu_get_thread_id();
    cpu->neg.can_do_io = true;
    current_cpu = cpu;
"""
assert s.count(old) == 1
s = s.replace(old, old + """    {
        const char *l = getenv("LAB_PIN");
        cpu_set_t set;
        int i;

        for (i = 0; l && *l && i < cpu->cpu_index; i++) {
            l = strchr(l, ',');
            l = l ? l + 1 : NULL;
        }
        if (l && *l) {
            CPU_ZERO(&set);
            CPU_SET(atoi(l), &set);
            if (sched_setaffinity(0, sizeof(set), &set)) {
                fprintf(stderr, "LAB_PIN: not possible\\n");
            }
        }
    }
""")
s = s.replace('#include "qemu/osdep.h"\n', '#include "qemu/osdep.h"\n#include <sched.h>\n', 1)
open(p, "w").write(s)
