/* kbench.c - what the operations of Linux cost: one line for each, in microseconds, the best of several rounds.
   Built with: gcc -O2 -static -pthread */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/futex.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <dirent.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
static const char *only;
static double secs = 0.25, secs0 = 0.25;
static const char *longer;      /* this one takes 8 seconds */

/* f(n) does the operation n times */
static void bench(const char *name, void (*f)(int), double per)
{
    int n = 1;
    double best = 1e30, t0, t, begin = now();
    if (only) {     /* parts of names with ; between them */
        char o[400], *p; int hit = 0;
        strncpy(o, only, 399); o[399] = 0;
        for (p = strtok(o, ";"); p; p = strtok(NULL, ";")) hit |= strstr(name, p) != NULL;
        if (!hit) return;
    }
    secs = longer && !strcmp(name, longer) ? 8 : secs0;
    if (secs > 7) { puts("KB LONG"); fflush(stdout); }
    for (;;) {      /* a round takes about 1/8 of the time */
        t0 = now(); f(n); t = now() - t0;
        if (t > secs * 1e6 / 8 || n > 1 << 28) break;
        n = t < 100 ? n * 8 : n * 2;
    }
    best = t / n;
    while (now() - begin < secs * 1e6 || t0 == 0) { t0 = now(); f(n); t = (now() - t0) / n; if (t < best) best = t; }
    printf("KB %-22s %10.3f\n", name, best / per); fflush(stdout);
}
static void pin(int c) { cpu_set_t s; CPU_ZERO(&s); if (c >= 0) CPU_SET(c, &s); else for (int i = 0; i < 64; i++) CPU_SET(i, &s); sched_setaffinity(0, sizeof s, &s); }
static volatile long sink;
static char *buf, *buf2;

static void b_loop(int n) { long x = n; for (int i = 0; i < n; i++) for (int k = 0; k < 1000; k++) { x = x * 5 + k; __asm__("" : "+r"(x)); } sink = x; }
static void b_copy(int n) { for (int i = 0; i < n; i++) { memcpy(buf, buf2, 1 << 20); __asm__("" ::: "memory"); } }
static void b_getppid(int n) { for (int i = 0; i < n; i++) syscall(SYS_getppid); }
static int zero, null;
static void b_write(int n) { for (int i = 0; i < n; i++) if (write(null, buf, 1) != 1) exit(1); }
static void b_read(int n) { for (int i = 0; i < n; i++) if (read(zero, buf, 1) != 1) exit(1); }
static void b_clock(int n) { struct timespec t; for (int i = 0; i < n; i++) clock_gettime(CLOCK_MONOTONIC, &t); }
static void b_open(int n) { for (int i = 0; i < n; i++) close(open("/etc/passwd", O_RDONLY)); }
static void b_stat(int n) { struct stat s; for (int i = 0; i < n; i++) stat("/etc/passwd", &s); }
static void b_noent(int n) { struct stat s; for (int i = 0; i < n; i++) stat("/usr/lib/none/x.so", &s); }
static void b_dir(int n) { for (int i = 0; i < n; i++) { DIR *d = opendir("/etc"); while (d && readdir(d)) ; if (d) closedir(d); } }
static int fds[2], fds2[2], ctl;
static void b_pipe1(int n) { char c = 0; for (int i = 0; i < n; i++) { if (write(fds[1], &c, 1) != 1 || read(fds[0], &c, 1) != 1) exit(1); } }
/* two processes that answer each other */
static pid_t partner;
static void pong_start(int cpu, int type) {
    if (type) { socketpair(AF_UNIX, SOCK_STREAM, 0, fds); fds2[0] = fds2[1] = -1; } else { if (pipe(fds) || pipe(fds2)) exit(1); }
    partner = fork();
    if (!partner) { char c[1024]; pin(cpu); for (;;) { if (type ? read(fds[1], c, 1024) <= 0 || write(fds[1], c, 1024) <= 0 : read(fds[0], c, 1) != 1 || write(fds2[1], c, 1) != 1) _exit(0); } }
}
static void b_pong(int n) { char c = 0; for (int i = 0; i < n; i++) if (write(fds[1], &c, 1) != 1 || read(fds2[0], &c, 1) != 1) exit(1); }
static void b_sock(int n) { char c[1024] = ""; for (int i = 0; i < n; i++) if (write(fds[0], c, 1024) != 1024 || read(fds[0], c, 1024) != 1024) exit(1); }
static void pong_end(void) { kill(partner, SIGKILL); waitpid(partner, NULL, 0); for (int i = 0; i < 2; i++) { close(fds[i]); if (fds2[i] >= 0) close(fds2[i]); } }
static int fut; static volatile int fut_stop;
static int fx(int *a, int op, int v) { return syscall(SYS_futex, a, op | FUTEX_PRIVATE_FLAG, v, NULL, NULL, 0); }
static void *fut_thread(void *p) { pin((long)p); while (!fut_stop) { while (__atomic_load_n(&fut, __ATOMIC_ACQUIRE) != 1 && !fut_stop) fx(&fut, FUTEX_WAIT, 0); __atomic_store_n(&fut, 0, __ATOMIC_RELEASE); fx(&fut, FUTEX_WAKE, 1); } return NULL; }
static void b_futex(int n) { for (int i = 0; i < n; i++) { __atomic_store_n(&fut, 1, __ATOMIC_RELEASE); fx(&fut, FUTEX_WAKE, 1); while (__atomic_load_n(&fut, __ATOMIC_ACQUIRE) != 0) fx(&fut, FUTEX_WAIT, 1); } }
static void b_wake0(int n) { int x = 0; for (int i = 0; i < n; i++) fx(&x, FUTEX_WAKE, 1); }
static int efd, ep;
static void b_epoll(int n) { uint64_t v = 1; struct epoll_event e; for (int i = 0; i < n; i++) if (write(efd, &v, 8) != 8 || epoll_wait(ep, &e, 1, -1) != 1 || read(efd, &v, 8) != 8) exit(1); }
static struct pollfd pfd[64];
static void b_poll(int n) { for (int i = 0; i < n; i++) poll(pfd, 64, 0); }
static void b_mmap(int n) { for (int i = 0; i < n; i++) munmap(mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), 65536); }
static void b_touch(int n) { for (int i = 0; i < n; i++) { char *p = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); madvise(p, 1 << 20, MADV_NOHUGEPAGE); for (int k = 0; k < 256; k++) p[k * 4096] = 1; munmap(p, 1 << 20); } }
static char *bigp;
static void b_dontneed(int n) { for (int i = 0; i < n; i++) { for (int k = 0; k < 256; k++) bigp[k * 4096] = 1; madvise(bigp, 1 << 20, MADV_DONTNEED); } }
static int exefd; static size_t exelen;
static void b_filemap(int n) { for (int i = 0; i < n; i++) { char *p = mmap(NULL, exelen, PROT_READ, MAP_PRIVATE, exefd, 0); for (size_t k = 0; k < exelen; k += 4096) sink += p[k]; munmap(p, exelen); } }
static void b_mprotect(int n) { for (int i = 0; i < n; i++) { mprotect(bigp, 65536, PROT_READ | PROT_EXEC); mprotect(bigp, 65536, PROT_READ | PROT_WRITE); } }
static void b_mprotect_w(int n) { for (int i = 0; i < n; i++) { mprotect(bigp, 65536, PROT_READ | PROT_WRITE); for (int k = 0; k < 16; k++) bigp[k * 4096] = i; mprotect(bigp, 65536, PROT_READ | PROT_EXEC); for (int k = 0; k < 16; k++) sink += bigp[k * 4096]; } }
static volatile int spin_stop;
static void *spinner(void *p) { pin((long)p); long x = 0; while (!spin_stop) { x++; __asm__("" : "+r"(x)); } return NULL; }
static void b_fork(int n) { for (int i = 0; i < n; i++) { pid_t p = fork(); if (!p) _exit(0); waitpid(p, NULL, 0); } }
static void b_vfexec(int n) { for (int i = 0; i < n; i++) { pid_t p = vfork(); if (!p) { execl("/proc/self/exe", "kbench", "-exit", NULL); _exit(1); } waitpid(p, NULL, 0); } }
static void b_dynexec(int n) { for (int i = 0; i < n; i++) { pid_t p = vfork(); if (!p) { execl("/bin/true", "true", NULL); _exit(1); } waitpid(p, NULL, 0); } }
static void b_sh(int n) { for (int i = 0; i < n; i++) { pid_t p = vfork(); if (!p) { execl("/bin/sh", "sh", "-c", "/bin/true; :", NULL); _exit(1); } waitpid(p, NULL, 0); } }
static void *nothing(void *p) { return p; }
static void b_thread(int n) { for (int i = 0; i < n; i++) { pthread_t t; pthread_create(&t, NULL, nothing, NULL); pthread_join(t, NULL); } }
static void on_sig(int s) { sink += s; }
static void b_signal(int n) { pid_t p = getpid(), t = syscall(SYS_gettid); for (int i = 0; i < n; i++) syscall(SYS_tgkill, p, t, SIGUSR1); }
static void on_segv(int s, siginfo_t *si, void *u) { (void)s; (void)u; mprotect((void *)((long)si->si_addr & -4096), 4096, PROT_READ | PROT_WRITE); }
static void b_segv(int n) { for (int i = 0; i < n; i++) { mprotect(bigp, 4096, PROT_NONE); *(volatile char *)bigp = 1; } }
static void b_yield(int n) { for (int i = 0; i < n; i++) sched_yield(); }
static void b_sleep(int n) { struct timespec t = { 0, 1000 }; for (int i = 0; i < n; i++) nanosleep(&t, NULL); }
static struct sockaddr_un sun; static int lst;
static void b_connect(int n) { for (int i = 0; i < n; i++) { int a = socket(AF_UNIX, SOCK_STREAM, 0); connect(a, (void *)&sun, sizeof sun); int b = accept(lst, NULL, NULL); close(a); close(b); } }
static int tmpf;
static void b_file(int n) { for (int i = 0; i < n; i++) { if (pwrite(tmpf, buf, 65536, 0) != 65536 || pread(tmpf, buf2, 65536, 0) != 65536) exit(1); } }
static void b_create(int n) { char f[40]; for (int i = 0; i < n; i++) { sprintf(f, "/dev/shm/kb%d", i & 7); int d = open(f, O_CREAT | O_RDWR, 0600); if (ftruncate(d, 4096)) exit(1); close(d); unlink(f); } }

int main(int c, char **v)
{
    pthread_t t; struct stat st; struct sigaction sa = { .sa_handler = on_sig };
    if (c > 1 && !strcmp(v[1], "-exit")) return 0;
    if (c > 1 && atof(v[1]) > 0) secs0 = atof(v[1]);
    if (c > 2 && v[2][0]) only = v[2];
    if (c > 3) longer = v[3];
    buf = malloc(1 << 20); buf2 = malloc(1 << 20); memset(buf, 1, 1 << 20); memset(buf2, 1, 1 << 20);
    zero = open("/dev/zero", O_RDONLY); null = open("/dev/null", O_WRONLY);
    pin(1);
    bench("loop 1000", b_loop, 1); bench("copy 1 MB", b_copy, 1);
    bench("getppid", b_getppid, 1); bench("write null", b_write, 1); bench("read zero", b_read, 1); bench("clock", b_clock, 1);
    bench("stat", b_stat, 1); bench("stat, not there", b_noent, 1); bench("open, close", b_open, 1); bench("list /etc", b_dir, 1);
    if (pipe(fds)) return 1; bench("pipe, one process", b_pipe1, 1); close(fds[0]); close(fds[1]);
    pong_start(1, 0); bench("pipe, same CPU", b_pong, 1); pong_end();
    pong_start(2, 0); bench("pipe, other CPU", b_pong, 1); pong_end();
    pong_start(1, 1); bench("socket 1K, same CPU", b_sock, 1); pong_end();
    pong_start(2, 1); bench("socket 1K, other CPU", b_sock, 1); pong_end();
    bench("futex wake nobody", b_wake0, 1);
    fut_stop = 0; pthread_create(&t, NULL, fut_thread, (void *)1L); bench("futex, same CPU", b_futex, 1); fut_stop = 1; __atomic_store_n(&fut, 1, __ATOMIC_RELEASE); fx(&fut, FUTEX_WAKE, 9); pthread_join(t, NULL); fut = 0;
    fut_stop = 0; pthread_create(&t, NULL, fut_thread, (void *)2L); bench("futex, other CPU", b_futex, 1); fut_stop = 1; __atomic_store_n(&fut, 1, __ATOMIC_RELEASE); fx(&fut, FUTEX_WAKE, 9); pthread_join(t, NULL); fut = 0;
    efd = eventfd(0, 0); ep = epoll_create1(0); { struct epoll_event e = { .events = EPOLLIN }; epoll_ctl(ep, EPOLL_CTL_ADD, efd, &e); } bench("eventfd + epoll", b_epoll, 1);
    for (int i = 0; i < 64; i++) pfd[i] = (struct pollfd) { .fd = eventfd(0, 0), .events = POLLIN }; bench("poll 64", b_poll, 1);
    bench("mmap, munmap 64K", b_mmap, 1); bench("new page", b_touch, 256);
    bigp = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); madvise(bigp, 1 << 20, MADV_NOHUGEPAGE); memset(bigp, 1, 1 << 20);
    bench("page, given back", b_dontneed, 256);
    exefd = open("/proc/self/exe", O_RDONLY); fstat(exefd, &st); exelen = st.st_size; bench("page of a file", b_filemap, (exelen + 4095) / 4096);
    memset(bigp, 1, 1 << 20); bench("mprotect 64K twice", b_mprotect, 1); bench("mprotect + 16 writes", b_mprotect_w, 1);
    pthread_create(&t, NULL, spinner, (void *)2L); bench("mprotect, 2 threads", b_mprotect, 1); bench("mprotect + 16w, 2 thr", b_mprotect_w, 1); spin_stop = 1; pthread_join(t, NULL);
    bench("fork", b_fork, 1); bench("exec static", b_vfexec, 1);
    if (!access("/bin/true", X_OK)) bench("exec /bin/true", b_dynexec, 1);
    if (!access("/bin/sh", X_OK)) bench("sh -c true", b_sh, 1);
    pin(-1); bench("exec static, any CPU", b_vfexec, 1); pin(1);
    bench("thread", b_thread, 1); pin(-1); bench("thread, any CPU", b_thread, 1); pin(1);
    sigaction(SIGUSR1, &sa, NULL); bench("signal", b_signal, 1);
    sa.sa_sigaction = on_segv; sa.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &sa, NULL); bench("SIGSEGV + mprotect", b_segv, 1);
    bench("yield", b_yield, 1); bench("sleep 1 us", b_sleep, 1);
    sun.sun_family = AF_UNIX; strcpy(sun.sun_path + 1, "kbench"); lst = socket(AF_UNIX, SOCK_STREAM, 0); bind(lst, (void *)&sun, sizeof sun); listen(lst, 16); bench("unix connect", b_connect, 1);
    tmpf = memfd_create("kb", 0); bench("memfd 64K w + r", b_file, 1);
    if (!access("/dev/shm", W_OK)) bench("create, delete", b_create, 1);
    puts("KB END");
    return 0;
}
