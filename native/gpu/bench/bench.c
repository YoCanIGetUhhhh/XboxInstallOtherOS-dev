#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/futex.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void put(const char *f, const char *t) { int h = open(f, O_WRONLY); if (h < 0 || write(h, t, strlen(t)) < 0) printf("  cannot write %s to %s\n", t, f); if (h >= 0) close(h); }
static void on(int cpu) { cpu_set_t s; CPU_ZERO(&s); if (cpu < 0) for (int i = 0; i < 8; i++) CPU_SET(i, &s); else CPU_SET(cpu, &s); sched_setaffinity(0, sizeof s, &s); }
static volatile uint32_t sink;
static void work(int n) { uint32_t v = 1; for (int i = 0; i < n; i++) v = v * 1664525 + 1013904223; sink = v; }
/* A question to a server as Wine does it: writev to a pipe, the server waits with epoll, reads, answers through another pipe */
static double server(int a, int b, int think, double secs)
{
    int q[2], r[2]; pipe(q); pipe(r); pid_t p = fork();
    if (!p) { on(b); int e = epoll_create1(0); struct epoll_event v = { .events = EPOLLIN }; epoll_ctl(e, EPOLL_CTL_ADD, q[0], &v); char t[64]; for (;;) { epoll_wait(e, &v, 1, -1); if (read(q[0], t, 64) <= 0) _exit(0); work(200); write(r[1], t, 64); } }
    on(a); char t[64] = "x"; struct iovec i[2] = { { t, 32 }, { t + 32, 32 } }; double s = now(), d; int n = 0; sigset_t all, old; sigfillset(&all);
    do { for (int k = 0; k < 50; k++) { sigprocmask(SIG_BLOCK, &all, &old); writev(q[1], i, 2); readv(r[0], i, 2); sigprocmask(SIG_SETMASK, &old, NULL); work(think); } n += 50; } while ((d = now() - s) < secs);
    kill(p, 9); waitpid(p, NULL, 0); close(q[0]); close(q[1]); close(r[0]); close(r[1]); on(-1); return d / n * 1e6;
}
static uint32_t fu[2]; static volatile int stop;
static void *other(void *x) { on((int)(long)x); uint32_t v = 0; while (!stop) { while (__atomic_load_n(&fu[0], __ATOMIC_ACQUIRE) == v && !stop) syscall(SYS_futex, &fu[0], FUTEX_WAIT_PRIVATE, v, NULL, NULL, 0); v = fu[0]; __atomic_store_n(&fu[1], v, __ATOMIC_RELEASE); syscall(SYS_futex, &fu[1], FUTEX_WAKE_PRIVATE, 1, NULL, NULL, 0); } return NULL; }
static double hand(int a, int b, int think, double secs)
{
    pthread_t t; stop = 0; fu[0] = fu[1] = 0; pthread_create(&t, NULL, other, (void *)(long)b); on(a); double s = now(), d; int n = 0; uint32_t v = 0;
    do { for (int k = 0; k < 50; k++) { v++; __atomic_store_n(&fu[0], v, __ATOMIC_RELEASE); syscall(SYS_futex, &fu[0], FUTEX_WAKE_PRIVATE, 1, NULL, NULL, 0); while (__atomic_load_n(&fu[1], __ATOMIC_ACQUIRE) != v) syscall(SYS_futex, &fu[1], FUTEX_WAIT_PRIVATE, v - 1, NULL, NULL, 0); work(think); } n += 50; } while ((d = now() - s) < secs);
    stop = 1; fu[0]++; syscall(SYS_futex, &fu[0], FUTEX_WAKE_PRIVATE, 1, NULL, NULL, 0); pthread_join(t, NULL); on(-1); return d / n * 1e6;
}
static double calls(int which, double secs)
{
    double s = now(), d; int n = 0; struct rusage u; do { for (int k = 0; k < 500; k++) switch (which) { case 0: syscall(SYS_getppid); break; case 1: sched_yield(); break; case 2: getrusage(RUSAGE_THREAD, &u); break; } n += 500; } while ((d = now() - s) < secs); return d / n * 1e6;
}
/* How much time a program loses to the timer: pieces of work of the same size, the shortest one is the time without an interrupt */
static void lost(double secs)
{
    int n = 20000; double best = 1, s, all = now(), sum = 0, over = 0; int c = 0, hits = 0;
    while (now() - all < secs) { s = now(); work(n); s = now() - s; if (s < best) best = s; sum += s; c++; }
    double b2 = best; all = now(); while (now() - all < secs) { s = now(); work(n); s = now() - s; if (s > b2 * 1.1 + 2e-6) { hits++; over += s - b2; } }
    printf("  timer: %d interrupts/s, %.1f us each, %.2f%% of the time lost\n", (int)(hits / secs), hits ? over / hits * 1e6 : 0, over / secs * 100);
}
static double walk(size_t mb, int stride, double secs)
{
    size_t n = mb << 20; char *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); madvise(p, n, MADV_NOHUGEPAGE); for (size_t i = 0; i < n; i += 4096) p[i] = 1;
    double s = now(), d; long c = 0; uint32_t v = 1, x = 0; size_t pages = n >> 12; do { for (int k = 0; k < 20000; k++) { v = v * 1664525 + 1013904223; x += p[(((uint64_t)v * pages) >> 32 << 12) + (v & 0xfc0)]; } c += 20000; } while ((d = now() - s) < secs); sink = x; munmap(p, n); return d / c * 1e9;
}
/* The disk: reads of one size at any place, by some threads at the same time.  O_DIRECT, so each one goes to the disk of the host */
static struct { int fd; size_t len, size; volatile int stop; } dk; static uint64_t disk_n; static double disk_worst;
static void *reader(void *x)
{
    uint64_t v = (long)x * 7919 + 1, n = 0; double w = 0; void *b = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0);
    while (!dk.stop) { v = v * 6364136223846793005ull + 1442695040888963407ull; off_t at = (off_t)((v >> 20) % (dk.size / dk.len)) * dk.len; double s = now(); if (pread(dk.fd, b, dk.len, at) != (ssize_t)dk.len) { printf("  read error\n"); break; } s = now() - s; if (s > w) w = s; n++; }
    __atomic_add_fetch(&disk_n, n, __ATOMIC_SEQ_CST); if (w > disk_worst) disk_worst = w; munmap(b, 1 << 20); return NULL;
}
static void disk(double secs)
{
    mkdir("/dev", 0755); mount("devtmpfs", "/dev", "devtmpfs", 0, 0); dk.fd = open("/dev/vda", O_RDONLY | O_DIRECT); if (dk.fd < 0) { printf("  no disk\n"); return; } dk.size = lseek(dk.fd, 0, SEEK_END); printf("disk of %zu MB\n", dk.size >> 20);
    static const int len[] = { 4, 48, 128 }, th[] = { 1, 4 };
    for (int t = 0; t < 2; t++) for (int l = 0; l < 3; l++) {
        pthread_t p[8]; dk.len = len[l] << 10; dk.stop = 0; disk_n = 0; disk_worst = 0; double s = now(); for (long i = 0; i < th[t]; i++) pthread_create(&p[i], NULL, reader, (void *)i); usleep(secs * 1e6); dk.stop = 1; for (int i = 0; i < th[t]; i++) pthread_join(p[i], NULL); s = now() - s;
        printf("  %d thread(s), %3d KB: %.3f ms for each read, longest %.1f ms, %.0f reads/s, %.0f MB/s\n", th[t], len[l], s * th[t] / disk_n * 1e3, disk_worst * 1e3, disk_n / s, disk_n / s * len[l] / 1024); }
}
static void features(void) { char t[4096] = ""; int h = open("/sys/kernel/debug/sched/features", O_RDONLY); if (h >= 0) { read(h, t, 4095); close(h); } printf("features: %s\n", t); h = open("/sys/kernel/debug/sched/base_slice_ns", O_RDONLY); memset(t, 0, 50); if (h >= 0) { read(h, t, 40); close(h); } printf("slice: %s", t); }
static void all(const char *name, double secs)
{
    printf("== %s\n", name);
    printf("  getppid %.2f, yield %.2f, getrusage %.2f us\n", calls(0, secs / 3), calls(1, secs / 3), calls(2, secs / 3));
    printf("  server: same CPU %.1f, other CPU %.1f, free %.1f us; ", server(0, 0, 0, secs), server(0, 1, 0, secs), server(-1, -1, 0, secs)); printf("with 100 us of work between: other CPU %.1f us\n", server(0, 1, 60000, secs));
    printf("  hand over: same CPU %.1f, other CPU %.1f us\n", hand(0, 0, 0, secs), hand(0, 1, 0, secs)); lost(secs); fflush(stdout);
}
int main(int c, char **v)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (getpid() != 1) { if (c > 1) { double s = now(); work(100000000); double ns = (now() - s) / 100; printf("work: %.2f ns for one round\n", ns * 1e3); all(v[1], 1); for (int t = 200; t <= 800; t *= 2) printf("  a question each %d us of work: other CPU %.1f us more, hand over %.1f us more\n", t, server(0, 1, t * 600, 1) - t * 600 * ns, hand(0, 1, t * 600, 1) - t * 600 * ns); } return 0; }
    mkdir("/proc", 0755); mkdir("/sys", 0755); mount("proc", "/proc", "proc", 0, 0); mount("sysfs", "/sys", "sysfs", 0, 0); mount("debugfs", "/sys/kernel/debug", "debugfs", 0, 0); mount("cgroup2", "/sys/fs/cgroup", "cgroup2", 0, 0);
    const char *m = getenv("BM"); double secs = 1; if (!m) m = "all"; printf("ready %s\n", m);
    double s = now(); work(100000000); double ns = (now() - s) / 100; printf("work: %.2f ns for one round\n", ns * 1e3); if (strchr(m, 'f')) features();
    if (strchr(m, 'a')) all("no group", secs);
    if (strchr(m, 'w')) for (int mb = 32; mb <= 768; mb *= 2) printf("walk %d MB: %.0f ns for one access\n", mb, walk(mb, 0, secs)), mb = mb == 512 ? 384 : mb;
    if (strchr(m, 'g')) {
        char p[200] = "/sys/fs/cgroup"; put("/sys/fs/cgroup/cgroup.subtree_control", "+cpu");
        for (int i = 0; i < 3; i++) { strcat(p, "/g"); mkdir(p, 0755); char f[260]; if (i < 2) { sprintf(f, "%s/cgroup.subtree_control", p); put(f, "+cpu"); } }
        char f[260]; sprintf(f, "%s/cgroup.procs", p); put(f, "1"); all("three groups with cpu", secs); put("/sys/fs/cgroup/cgroup.procs", "1"); all("no group again", secs);
    }
    if (strchr(m, 'd')) disk(3);
    if (strchr(m, 'b')) { pid_t q[4]; int n = sysconf(_SC_NPROCESSORS_ONLN); for (int i = 1; i < n; i++) if (!(q[i] = fork())) { on(i); for (;;) work(100000); } on(0); printf("all CPUs busy:\n"); usleep(200000); lost(3); for (int i = 1; i < n; i++) kill(q[i], 9), waitpid(q[i], NULL, 0); on(-1); }
    if (strchr(m, 'q')) for (int t = 100; t <= 1600; t *= 2) printf("a question each %d us of work: other CPU %.1f us more, hand over %.1f us more\n", t, server(0, 1, t * 600, 1.5) - t * 600 * ns, hand(0, 1, t * 600, 1.5) - t * 600 * ns);
    if (strchr(m, 'h')) { put("/sys/kernel/debug/sched/features", "HRTICK"); features(); all("HRTICK", secs); }
    printf("done\n"); fflush(stdout); sync(); reboot(RB_POWER_OFF); for (;;) pause();
}
