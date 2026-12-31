/* What does it cost if a program uses more memory than the table of addresses has place for?  Jumps from page to page in random order. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/reboot.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static uint64_t seed = 88172645463325252ull;
static uint64_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static void run(int mb, int near, double secs)
{
    size_t pages = (size_t)mb << 8; char *m = mmap(0, pages << 12, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) { printf("%d MB: no memory\n", mb); return; }
    madvise(m, pages << 12, MADV_NOHUGEPAGE);
    uint32_t *o = malloc(pages * 4); for (size_t i = 0; i < pages; i++) o[i] = i;
    /* @near pages at a time are neighbours, as with larger pieces of data */
    size_t n = pages / near; for (size_t i = n - 1; i > 0; i--) { size_t j = rnd() % (i + 1); for (int k = 0; k < near; k++) { uint32_t t = o[i * near + k]; o[i * near + k] = o[j * near + k]; o[j * near + k] = t; } }
    char **first = 0, **last = 0; for (size_t i = 0; i < n * near; i++) { char **p = (char **)(m + ((size_t)o[i] << 12) + (rnd() % 60) * 64); if (last) *last = (char *)p; else first = p; last = p; } *last = (char *)first;
    char **p = first; for (size_t i = 0; i < pages * 2; i++) { p[1] = (char *)i; p = (char **)*p; }
    double t = now(); size_t s = 0; do { for (int i = 0; i < 20000; i++) { p[1] = (char *)s; p = (char **)*p; } s += 20000; } while (now() - t < secs * 1e9);
    t = now() - t; printf("%4d MB, %d neighbours: %6.0f ns for each page (%zu)\n", mb, near, t / s, (size_t)p & 1); fflush(stdout); munmap(m, pages << 12); free(o);
}
static int test(int argc, char **argv)
{
    int only = argc > 1 ? atoi(argv[1]) : 0; double secs = argc > 2 ? atof(argv[2]) : 1.5;
    if (only) { run(only, 1, secs); return 0; }
    static const int size[] = { 4, 30, 100, 200, 400, 700 };
    for (int k = 0; k < 6; k++) run(size[k], 1, secs); run(400, 4, secs); run(700, 4, secs); printf("END\n"); fflush(stdout);
    return 0;
}
int main(int argc, char **argv)
{
    if (getpid() != 1) return test(argc, argv);
    if (!fork()) return test(argc, argv);
    wait(0); sleep(1); reboot(RB_POWER_OFF); for (;;) pause();
}
