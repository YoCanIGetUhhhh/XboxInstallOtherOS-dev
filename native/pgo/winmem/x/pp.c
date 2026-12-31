/* What a question to another program costs in Linux: through a pipe, a futex, a socket; and single calls of the system */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sched.h>
#include <time.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <linux/futex.h>
#include <sys/socket.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/reboot.h>
#include <sys/epoll.h>
#include <poll.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static void on(int c) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(c, &s); sched_setaffinity(0, sizeof s, &s); }
static int fut(int *u, int op, int v) { return syscall(SYS_futex, u, op, v, 0, 0, 0); }
static void ask(const char *what, int same, int n)
{
    int a[2], b[2]; char c = 0; int *u = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); int kind = *what;
    if (kind == 'p') { if (pipe(a) || pipe(b)) return; } else if (kind == 's') { socketpair(AF_UNIX, SOCK_STREAM, 0, a); b[0] = a[0]; b[1] = a[1]; }
    pid_t p = fork();
    if (!p) { on(same ? 0 : 1);
        for (int i = 0; i < n; i++) {
            if (kind == 'p') { if (read(a[0], &c, 1) != 1) _exit(1); if (write(b[1], &c, 1) != 1) _exit(1); }
            else if (kind == 's') { if (read(a[1], &c, 1) != 1) _exit(1); if (write(a[1], &c, 1) != 1) _exit(1); }
            else { while (__atomic_load_n(u, 5) != 2 * i + 1) fut(u, FUTEX_WAIT, 2 * i); __atomic_store_n(u, 2 * i + 2, 5); fut(u, FUTEX_WAKE, 1); } }
        _exit(0); }
    on(0); double t = now();
    for (int i = 0; i < n; i++) {
        if (kind == 'p') { if (write(a[1], &c, 1) != 1) break; if (read(b[0], &c, 1) != 1) break; }
        else if (kind == 's') { if (write(a[0], &c, 1) != 1) break; if (read(a[0], &c, 1) != 1) break; }
        else { __atomic_store_n(u, 2 * i + 1, 5); fut(u, FUTEX_WAKE, 1); while (__atomic_load_n(u, 5) != 2 * i + 2) fut(u, FUTEX_WAIT, 2 * i + 1); } }
    t = now() - t; waitpid(p, 0, 0); printf("%-10s %s: %6.0f ns for a question and its answer\n", what, same ? "same CPU   " : "another CPU", t / n); fflush(stdout);
    if (kind != 'f') { close(a[0]); close(a[1]); if (kind == 'p') { close(b[0]); close(b[1]); } }
}
#define COST(name, n, ...) do { double t = now(); for (int i = 0; i < (n); i++) { __VA_ARGS__; } t = now() - t; printf("%-34s %6.0f ns\n", name, t / (n)); fflush(stdout); } while (0)
static int test(int argc, char **argv)
{
    int cpus = sysconf(_SC_NPROCESSORS_ONLN), only = argc > 1 ? atoi(argv[1]) : 0; on(0); double warm = now(); while (now() - warm < 3e8) getppid();
    for (int r = 0; r < (only ? 1 : 2); r++) {
        int n = only ? 1000000 : 60000;
        if (!only || only == 1) ask("pipe", 1, n); if (!only || only == 2) ask("futex", 1, n); if (!only || only == 3) ask("socket", 1, n);
        if (cpus > 1) { if (!only || only == 4) ask("pipe", 0, n); if (!only || only == 5) ask("futex", 0, n); }
    }
    if (only) return 0;
    char b[64]; int p[2]; if (pipe(p)) return 1; int e = epoll_create1(0); struct epoll_event ev = { EPOLLIN }; epoll_ctl(e, EPOLL_CTL_ADD, p[0], &ev); struct pollfd pf = { p[0], POLLIN, 0 }; struct timespec ts;
    COST("getppid", 200000, getppid()); COST("write + read, 1 byte, own pipe", 100000, (void)!write(p[1], b, 1); (void)!read(p[0], b, 1)); COST("write + read, 64 bytes", 100000, (void)!write(p[1], b, 64); (void)!read(p[0], b, 64));
    COST("epoll_wait, nothing there", 100000, epoll_wait(e, &ev, 1, 0)); COST("poll, nothing there", 100000, poll(&pf, 1, 0)); COST("sched_yield", 100000, sched_yield()); COST("clock_gettime", 200000, clock_gettime(CLOCK_MONOTONIC, &ts));
    char *m = mmap(0, 64 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); madvise(m, 64 << 20, MADV_NOHUGEPAGE); COST("a new page of memory", 16000, m[(size_t)i * 4096] = 1); COST("mprotect, one page", 20000, mprotect(m, 4096, i & 1 ? PROT_READ : PROT_READ | PROT_WRITE));
    COST("madvise + touch, one page", 20000, madvise(m, 4096, MADV_DONTNEED); m[0] = 1); COST("fork + exit + wait", 200, { pid_t q = fork(); if (!q) _exit(0); waitpid(q, 0, 0); });
    return 0;
}
int main(int argc, char **argv)
{
    if (getpid() != 1) return test(argc, argv);
    if (!fork()) return test(argc, argv);
    wait(0); sleep(1); reboot(RB_POWER_OFF); for (;;) pause();
}
