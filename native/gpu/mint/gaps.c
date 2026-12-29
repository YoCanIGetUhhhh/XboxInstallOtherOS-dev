/* gaps: how much time interrupts take away from a program that only computes */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/wait.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static inline uint64_t tsc(void) { uint32_t a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return (uint64_t)d << 32 | a; }
static void irqs(const char *what) { char b[65536]; int f = open("/proc/interrupts", O_RDONLY), n = f < 0 ? 0 : read(f, b, sizeof b - 1), m; while (n > 0 && (m = read(f, b + n, sizeof b - 1 - n)) > 0) n += m; if (f >= 0) close(f); b[n > 0 ? n : 0] = 0; for (char *l = strtok(b, "\n"); l; l = strtok(NULL, "\n")) if (strstr(l, "LOC:") || strstr(l, "RES:") || strstr(l, "CAL:") || strstr(l, "TLB:")) printf("GAPS %s %s\n", what, l); }
/* Two programs that wait for each other all the time, each on its own CPU, or both where Linux wants */
static void pingpong(int pin)
{
    int a[2], b[2]; char x = 0; if (pipe(a) || pipe(b)) return; int p = fork();
    if (pin) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(p ? 0 : 1, &s); sched_setaffinity(0, sizeof s, &s); }
    if (!p) { while (read(a[0], &x, 1) == 1 && x != 'e') if (write(b[1], &x, 1) != 1) break; _exit(0); }
    double best = 1e9; for (int r = 0; r < 5; r++) { double t = now(); for (int i = 0; i < 3000; i++) { if (write(a[1], &x, 1) != 1 || read(b[0], &x, 1) != 1) break; } t = (now() - t) / 3; if (t < best) best = t; }
    x = 'e'; if (write(a[1], &x, 1) != 1) return; wait(NULL); printf("GAPS question and answer, %s: %.1f us\n", pin ? "two CPUs" : "as Linux likes", best); fflush(stdout);
}
static void sleeps(void) { double t = now(); for (int i = 0; i < 1000; i++) { struct timespec s = { 0, 1000000 }; nanosleep(&s, NULL); } printf("GAPS sleeping 1 ms takes %.3f ms\n", (now() - t) / 1000); fflush(stdout); }
int main(int c, char **v)
{
    if (c > 1 && !strcmp(v[1], "pp")) { pingpong(1); pingpong(0); sleeps(); return 0; }
    if (c > 2 && !strcmp(v[1], "spin")) { double end = now() + atof(v[2]) * 1000; volatile double x = 1; while (now() < end) for (int i = 0; i < 100000; i++) x = x * 1.0000001; return 0; }
    int first = getpid() == 1, secs = 5; if (first) { mount("proc", "/proc", "proc", 0, 0); mount("sysfs", "/sys", "sysfs", 0, 0); mount("devtmpfs", "/dev", "devtmpfs", 0, 0); }
    int n = sysconf(_SC_NPROCESSORS_ONLN); irqs("before");
    double a = now(); uint64_t t = tsc(); usleep(200000); double mhz = (tsc() - t) / ((now() - a) * 1000);
    for (int k = 1; k <= n; k += n > 1 ? n - 1 : 1) {
        for (int i = 0; i < k; i++) if (!fork()) {
            cpu_set_t s; CPU_ZERO(&s); CPU_SET(i, &s); sched_setaffinity(0, sizeof s, &s); usleep(100000);
            uint64_t from = tsc(), last = from, end = from + (uint64_t)(secs * 1e6 * mhz), lost = 0, most = 0, lim = (uint64_t)(1.5 * mhz); unsigned gaps = 0, big = 0; uint64_t loops = 0;
            while (last < end) { uint64_t x = tsc(), d = x - last; loops++; if (d > lim) { gaps++; lost += d; if (d > most) most = d; if (d > 100 * mhz) big++; } last = x; }
            printf("GAPS %d busy, CPU %d: %.2f %% lost, %.0f gaps/s, %.1f us each, longest %.0f us, %u over 100 us, %.1f M loops/s\n", k, i, 100.0 * lost / (last - from), gaps / (double)secs, gaps ? lost / mhz / gaps : 0, most / mhz, big, loops / 1e6 / secs); fflush(stdout); _exit(0); }
        while (wait(NULL) > 0) ;
        if (n == 1) break;
    }
    irqs("after"); printf("GAPS end\n"); fflush(stdout); if (first) { sync(); reboot(RB_POWER_OFF); for (;;) pause(); } return 0;
}
