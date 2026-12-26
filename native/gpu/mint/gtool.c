#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int dial(int port, int nb) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) }; int s = socket(AF_INET, SOCK_STREAM | (nb ? SOCK_NONBLOCK : 0), 0), one = 1;
    inet_aton("10.0.2.2", &a.sin_addr); setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (connect(s, (void *)&a, sizeof a) && errno != EINPROGRESS) { perror("connect"); close(s); return -1; }
    return s;
}
int main(int c, char **v) {
    if (c > 3 && !strcmp(v[1], "mem")) {                 /* mem MB seconds */
        size_t n = strtoul(v[2], 0, 0) * 256; double end; unsigned bad = 0, rounds = 0;
        uint64_t *p = mmap(0, n * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) { perror("mmap"); return 1; }
        double t0 = now();
        for (size_t i = 0; i < n; i++) { p[i * 512] = i * 0x9e3779b97f4a7c15ull; p[i * 512 + 511] = ~i; }
        printf("mem: filled %zu MB in %.2f s\n", n / 256, now() - t0); fflush(stdout);
        end = now() + atof(v[3]);
        do {
            for (size_t i = 0; i < n; i++) if (p[i * 512] != i * 0x9e3779b97f4a7c15ull || p[i * 512 + 511] != ~i || p[i * 512 + 77]) bad++;
            rounds++; usleep(100000);
        } while (now() < end);
        printf("mem: %u rounds, %u wrong pages\n", rounds, bad); return bad != 0;
    }
    if (c > 3 && !strcmp(v[1], "disk")) {                /* disk MB seconds : O_DIRECT writes and reads of /dev/vda with new memory each time */
        size_t n = strtoul(v[2], 0, 0) << 20; int f = open("/dev/vda", O_RDWR | O_DIRECT); double end = now() + atof(v[3]); unsigned r = 0, bad = 0, err = 0;
        if (f < 0) { perror("vda"); return 1; }
        do { uint64_t *p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *q;
            for (size_t i = 0; i < n / 8; i += 64) p[i] = (i ^ r) * 0x9e3779b97f4a7c15ull;
            for (size_t o = 0; o < n; o += 1 << 20) if (pwrite(f, (char *)p + o, 1 << 20, o) != 1 << 20) err++;
            munmap(p, n); q = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            for (size_t o = 0; o < n; o += 1 << 20) if (pread(f, (char *)q + o, 1 << 20, o) != 1 << 20) err++;
            for (size_t i = 0; i < n / 8; i += 64) if (q[i] != (i ^ r) * 0x9e3779b97f4a7c15ull) bad++;
            munmap(q, n); r++;
        } while (now() < end);
        printf("disk: %u rounds of %zu MB, %u errors, %u wrong\n", r, n >> 20, err, bad); return bad || err;
    }
    if (c > 3 && !strcmp(v[1], "churn")) {               /* churn MB seconds : takes and gives back memory all the time */
        size_t n = strtoul(v[2], 0, 0) * 256; double end = now() + atof(v[3]); unsigned r = 0, bad = 0;
        do { size_t k = n / 2 + rand() % (n / 2); uint64_t *p = mmap(0, k * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            for (size_t i = 0; i < k; i++) { if (p[i * 512 + 99]) bad++; p[i * 512 + 99] = i + r; }
            for (size_t i = 0; i < k; i++) if (p[i * 512 + 99] != i + r) bad++;
            munmap(p, k * 4096); r++; } while (now() < end);
        printf("churn: %u rounds, %u wrong\n", r, bad); return bad != 0;
    }
    if (c > 3 && !strcmp(v[1], "conn")) {                /* conn N port */
        int n = atoi(v[2]), port = atoi(v[3]), ok = 0, sent = 0; int *s = calloc(n, sizeof *s); char *got = calloc(n, 1), *up = calloc(n, 1);
        struct pollfd *p = calloc(n, sizeof *p); double t0 = now(), last = 0;
        for (int i = 0; i < n; i++) s[i] = dial(port, 1);
        while (ok < n && now() - t0 < 30) {
            for (int i = 0; i < n; i++) { p[i].fd = got[i] ? -1 : s[i]; p[i].events = up[i] ? POLLIN : POLLOUT; }
            if (poll(p, n, 1000) < 0) break;
            for (int i = 0; i < n; i++) if (!got[i] && p[i].revents) {
                char b[64];
                if (!up[i]) { int e = 0; socklen_t l = sizeof e; getsockopt(s[i], SOL_SOCKET, SO_ERROR, &e, &l); if (e) { got[i] = 2; continue; } snprintf(b, sizeof b, "hello %d\n", i); if (write(s[i], b, strlen(b)) > 0) { up[i] = 1; sent++; } }
                else { int r = read(s[i], b, sizeof b); if (r > 0) { ok++; got[i] = 1; last = now() - t0; } else got[i] = 2; }
            }
        }
        printf("conn: %d opened, %d connected, %d answered, the last after %.2f s\n", n, sent, ok, last);
        /* and a new one while all of these are open */
        { double t = now(); char b[8]; int x = dial(port, 0); struct timeval tv = { 10 }; setsockopt(x, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); int r = write(x, "x\n", 2) == 2 ? read(x, b, 8) : -1; printf("conn: one more: %s after %.3f s\n", r > 0 ? "answer" : "NO ANSWER", now() - t); }
        return ok != n;
    }
    if (c > 3 && !strcmp(v[1], "ref")) {                /* ref PORT seconds : how long until a refused connection is known? */
        double t0 = now(); int s = dial(atoi(v[2]), 1), e = 0; socklen_t l = sizeof e; struct pollfd p = { s, POLLOUT };
        int r = poll(&p, 1, atoi(v[3]) * 1000); getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l);
        printf("ref: port %s: %s after %.2f s\n", v[2], r <= 0 ? "NOTHING" : e ? strerror(e) : "connected", now() - t0); return 0;
    }
    if (c > 3 && !strcmp(v[1], "nap")) {                /* nap us times : how late does a sleep end? */
        int us = atoi(v[2]), n = atoi(v[3]); double all = 0, most = 0, t0 = now(); static double d[100000];
        for (int i = 0; i < n; i++) { struct timespec t = { us / 1000000, us % 1000000 * 1000 }; double a = now(); clock_nanosleep(CLOCK_MONOTONIC, 0, &t, 0); d[i] = (now() - a) * 1e3 - us / 1e3; all += d[i]; if (d[i] > most) most = d[i]; }
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n && i <= n * 9 / 10; j++) if (d[j] < d[i]) { double x = d[i]; d[i] = d[j]; d[j] = x; }
        printf("nap: %6.2f ms, late by %.2f ms on average, half of them %.2f, 90%% %.2f, most %.2f (%d in %.1f s)\n", us / 1e3, all / n, d[n / 2], d[n * 9 / 10], most, n, now() - t0); return 0;
    }
    if (c > 2 && !strcmp(v[1], "busy")) {                /* busy seconds : how much work gets done, how many clock interrupts? */
        double end = now() + atof(v[2]), t0 = now(); unsigned long x = 1, k = 0; long a = 0, b = 0; char l[400]; FILE *f = fopen("/proc/interrupts", "r");
        while (fgets(l, 400, f)) if (strstr(l, "LOC:")) sscanf(strstr(l, "LOC:") + 4, "%ld", &a), a += strtol(strstr(l, "LOC:") + 4 + 12, 0, 10); fclose(f);
        while (now() < end) { for (int i = 0; i < 20000; i++) x = x * 6364136223846793005ul + (x >> 33); k++; }
        f = fopen("/proc/interrupts", "r"); while (fgets(l, 400, f)) if (strstr(l, "LOC:")) sscanf(strstr(l, "LOC:") + 4, "%ld", &b), b += strtol(strstr(l, "LOC:") + 4 + 12, 0, 10); fclose(f);
        printf("busy: %.0f units/s, %.0f clock interrupts/s%s\n", k / (now() - t0), (b - a) / (now() - t0), x ? "" : " "); return 0;
    }
    if (c > 3 && !strcmp(v[1], "lat")) {                 /* lat N port */
        int n = atoi(v[2]), s = dial(atoi(v[3]), 0); char b[8]; double t0 = now();
        for (int i = 0; i < n; i++) { if (write(s, "y\n", 2) != 2 || read(s, b, 8) <= 0) { puts("lat: failed"); return 1; } }
        printf("lat: %d questions one after the other, %.0f us each\n", n, (now() - t0) * 1e6 / n); return 0;
    }
    if (c > 3 && !strcmp(v[1], "bulk")) {                /* bulk MB port : the server sends so much */
        long want = atol(v[2]) << 20, got = 0; int s = dial(atoi(v[3]), 0); static char b[1 << 17]; double t0 = now(); int r;
        dprintf(s, "%ld\n", want); while (got < want && (r = read(s, b, sizeof b)) > 0) got += r;
        printf("bulk: %ld MB in %.2f s, %.0f MB/s\n", got >> 20, now() - t0, got / 1e6 / (now() - t0)); return got != want;
    }
    if (c > 5 && !strcmp(v[1], "pat")) {                /* pat down|up MB port pause_us : with a pattern; the reader pauses after each 64 KB */
        long want = atol(v[3]) << 20, n = 0, bad = 0; int s = dial(atoi(v[4]), 0), p = atoi(v[5]), r, down = v[2][0] == 'd'; static unsigned char b[1 << 16]; double t0 = now();
        dprintf(s, "%c%ld %d\n", down ? 'P' : 'Q', want, p);
        if (down) { while (n < want && (r = read(s, b, sizeof b)) > 0) { for (int i = 0; i < r; i++) bad += b[i] != (unsigned char)((n + i) * 7 + ((n + i) >> 8)); n += r; if (p && (n & 0xffff) < r) usleep(p); } }
        else { char a[32] = ""; while (n < want) { int k = want - n > (long)sizeof b ? (int)sizeof b : (int)(want - n); for (int i = 0; i < k; i++) b[i] = (n + i) * 7 + ((n + i) >> 8); for (int o = 0; o < k; o += r) if ((r = write(s, b + o, k - o)) <= 0) { bad = 1; n = want; break; } n += k; }
            r = read(s, a, 31); if (r <= 0 || strncmp(a, "good", 4)) bad++; }
        printf("pat %s: %ld MB in %.2f s, %.1f MB/s, %s\n", v[2], n >> 20, now() - t0, n / 1e6 / (now() - t0), bad || n < want ? "WRONG" : "right"); return bad != 0;
    }
    if (c > 3 && !strcmp(v[1], "up")) {                /* up MB port : the server reads so much */
        long want = atol(v[2]) << 20, sent = 0; int s = dial(atoi(v[3]), 0); static char b[1 << 17]; double t0 = now(); int r;
        dprintf(s, "-%ld\n", want); while (sent < want && (r = write(s, b, sizeof b)) > 0) sent += r;
        r = read(s, b, 8); printf("up: %ld MB in %.2f s, %.0f MB/s\n", sent >> 20, now() - t0, sent / 1e6 / (now() - t0)); return r <= 0;
    }
    return 2;
}
