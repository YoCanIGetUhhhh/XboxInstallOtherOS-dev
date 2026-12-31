/*
 * stands.c.inc - why does the main thread of a game not work?  For the log, one line per minute
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * The busiest thread of a Windows game works for 60 to 90 % of the time, and its pictures are late all the same.  At each look
 * that finds it standing still, the memory of the guest says whether it could go on but all CPUs work for others, or whether it
 * waits, and who works in the meantime: another thread of the game, Wine's server, other programs or nobody.  The memory of the
 * guest is only read.  Which thread it is: the busiest one of the minute before, if it kept a third of a CPU busy.
 */

#define STAND_CPUS      8
#define STAND_CALLS     24

static struct {
    vaddr task;
    char who[TASK_NAME];            /* cpu_task_names gets new numbers each minute */
    int tgid;
    unsigned looks, works, ready, game, server, others, nobody;
    struct {
        int nr;                     /* + 1; for a program with 32 bits negative */
        unsigned n;
    } call[STAND_CALLS];            /* the calls of Linux in which it waits */
} cpu_stand;
QEMU_BUILD_BUG_ON(ARRAY_SIZE(cpu_stand_now) != STAND_CPUS);

static void cpu_stand_look(void)
{
    Waits *w = cpu_parts_waits;
    bool any = false, game = false, server = false;
    uint32_t state = 0;
    char name[TASK_NAME];
    uint64_t r[21];

    if (!cpu_stand.task || !w || !cpu_parts_files) {
        return;
    }
    if (!cpu_task_read(first_cpu, cpu_stand.task + w->comm, name, TASK_NAME) || (name[TASK_NAME - 1] = 0, strcmp(name, cpu_stand.who))) {
        cpu_stand.task = 0;         /* it has ended */
        return;
    }
    cpu_stand.looks++;
    for (int i = 0; i < STAND_CPUS; i++) {
        if (cpu_stand_now[i] == cpu_stand.task) {
            cpu_stand.works++;
            return;
        }
        if (cpu_stand_now[i]) {
            any = true;
            if ((int)waits_kernel(w, cpu_stand_now[i] + w->tgid, 4) == cpu_stand.tgid) {
                game = true;
            } else if (cpu_task_read(first_cpu, cpu_stand_now[i] + w->comm, name, TASK_NAME) && !strncmp(name, "wineserver", 10)) {
                server = true;
            }
        }
    }
    if (!cpu_task_read(first_cpu, cpu_stand.task + w->state, &state, 4)) {
        return;
    }
    if (!state) {
        cpu_stand.ready++;
        return;
    }
    if (game) {
        cpu_stand.game++;
    } else if (server) {
        cpu_stand.server++;
    } else if (any) {
        cpu_stand.others++;
    } else {
        cpu_stand.nobody++;
    }
    if (waits_regs(w, cpu_stand.task, r)) {
        int nr = r[17] == 0x23 ? -(int)r[15] - 1 : (int)r[15] + 1;

        for (int i = 0; i < STAND_CALLS; i++) {
            if (!cpu_stand.call[i].n) {
                cpu_stand.call[i].nr = nr;
            }
            if (cpu_stand.call[i].nr == nr) {
                cpu_stand.call[i].n++;
                break;
            }
        }
    }
}

/* At the end of a minute, before the counts of the threads are gone */
static void cpu_stand_line(unsigned steps)
{
    Waits *w = cpu_parts_waits;
    int best = -1;

    if (cpu_stand.looks >= 200) {
        double k = 100.0 / cpu_stand.looks;
        char s[200] = "";
        int pos = 0;

        for (int i = 0; i < 4; i++) {
            int b = 0;

            for (int j = 1; j < STAND_CALLS; j++) {
                b = cpu_stand.call[j].n > cpu_stand.call[b].n ? j : b;
            }
            if (cpu_stand.call[b].n * k < 1) {
                break;
            }
            pos += snprintf(s + pos, sizeof(s) - pos, "%s call %d %.0f%%", pos ? "," : "; it waits in", abs(cpu_stand.call[b].nr) - 1, cpu_stand.call[b].n * k);
            cpu_stand.call[b].n = 0;
        }
        fprintf(stderr, "time, the busiest thread of %s works for %.0f%% of the time, could work but all CPUs are taken %.0f%%; it waits while "
                "other threads of its program work %.0f%%, Wine's server %.0f%%, only other programs %.0f%%, nobody %.0f%%%s\n",
                cpu_stand.who, cpu_stand.works * k, cpu_stand.ready * k, cpu_stand.game * k, cpu_stand.server * k,
                cpu_stand.others * k, cpu_stand.nobody * k, s);
        fflush(stderr);
    }
    memset(&cpu_stand, 0, sizeof(cpu_stand));
    for (int i = 0; i < THREADS_ROOM; i++) {
        if (cpu_threads[i].n * 100ull >= 33ull * steps && strncmp(cpu_task_names[cpu_threads[i].name].name, "swapper/", 8) &&
            (best < 0 || cpu_threads[i].n > cpu_threads[best].n)) {
            best = i;
        }
    }
    if (best >= 0 && w && cpu_parts_files) {
        cpu_stand.task = cpu_threads[best].task;
        pstrcpy(cpu_stand.who, TASK_NAME, cpu_task_names[cpu_threads[best].name].name);
        cpu_stand.tgid = waits_kernel(w, cpu_stand.task + w->tgid, 4);
    }
}
