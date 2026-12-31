/* wp.c : as wm.c, with several CPUs that change the page tables of each other: pages, whole tables and top tables come and go, and what was
   behind an address is used for something else as soon as all CPUs have been told.  Everything that is read, written and run is compared with
   what the page tables said, and the marks "accessed" and "dirty" must not get lost.  s=seed c=CPUs n=steps for each one, in thousands */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long u64;
#define BASE 0xffffffff80000000ul
#define P2V(p) ((void *)(BASE + (u64)(p)))
#define PG 4096ul
#define APIC(r) (*(volatile u32 *)(0xfffffffffee00000ul + (r)))
#define V(x) (*(volatile typeof(x) *)&(x))
static inline void barrier(void) { asm volatile("" ::: "memory"); }
static inline void outb(u16 p, u8 v) { asm volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; asm volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void invlpg(u64 a) { asm volatile("invlpg (%0)" :: "r"(a) : "memory"); }
static inline void lcr3(u64 a) { asm volatile("movq %0, %%cr3" :: "r"(a) : "memory"); }
static inline u64 rcr2(void) { u64 v; asm volatile("movq %%cr2, %0" : "=r"(v)); return v; }
static inline u64 tsc(void) { u32 a, d; asm volatile("rdtsc" : "=a"(a), "=d"(d)); return (u64)d << 32 | a; }
static inline void pause(void) { asm volatile("pause" ::: "memory"); }
static inline u32 xchg(volatile u32 *p, u32 v) { asm volatile("xchgl %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
static inline u64 xchgq(volatile u64 *p, u64 v) { asm volatile("xchgq %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
static inline void set(volatile u32 *p, u32 v) { asm volatile("lock orl %1, %0" : "+m"(*p) : "r"(v) : "memory"); }
static inline void clr(volatile u32 *p, u32 v) { asm volatile("lock andl %1, %0" : "+m"(*p) : "r"(~v) : "memory"); }
static inline u32 inc(volatile u32 *p, u32 v) { asm volatile("lock xaddl %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
static void lock(volatile u32 *l) { while (xchg(l, 1)) while (*l) pause(); }
static void unlock(volatile u32 *l) { barrier(); *l = 0; }
static void pge(void) { u64 c; asm volatile("pushfq; cli; movq %%cr4, %0; movq %0, %%rcx; andq $~0x80, %%rcx; movq %%rcx, %%cr4; movq %0, %%cr4; popfq" : "=&r"(c) :: "rcx", "memory"); }
static void put(char c) { if (c == '\n') put('\r'); while (!(inb(0x3fd) & 0x20)); outb(0x3f8, c); }
static void str(const char *s) { while (*s) put(*s++); }
static void hex(u64 v) { char b[17]; int i = 16; b[16] = 0; do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); str(b + i); }
static void dec(u64 v) { char b[21]; int i = 20; b[20] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); str(b + i); }
typedef struct { u64 r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax, vec, err, rip, cs, fl, rsp, ss; } regs;
extern char vectors[], fix_read[], fix_write[], bad_read[], bad_write[], bad_exec[], user_code[], user_code_end[], tramp[], tramp_end[], _end[]; extern u64 gdt[]; extern u64 pml4[], pdpt[];
int try_read(const void *va, u32 *v), try_write(void *va, u32 v), try_exec(const void *va, u32 *v), user(int op, const void *va, u32 *v); void user_leave(int r, u32 v);

#define CPUS 8
enum { READS, WRITES, RUNS, CHANGES, CLEANED, TABLES, SWITCHES, TOPS, SKIPPED, FAULTS, CALLS, TICKS, LARGE, KEPT, DONE };
typedef struct cpu { struct cpu *self; u64 stack; u8 *tss; u64 ustack; int nr, cur; u64 urip; u64 exec_va, seed, step, done[DONE]; u8 t[128] __attribute__((aligned(16))); } cpu;
static cpu cpus[CPUS]; static int ncpu = 1; static volatile u32 up = 1, go, finished, printing, big_lock; static volatile u32 wrong_n;
static inline cpu *me(void) { cpu *c; asm("movq %%gs:0, %0" : "=r"(c)); return c; }
static u32 rnd(void) { cpu *c = me(); c->seed ^= c->seed << 13; c->seed ^= c->seed >> 7; c->seed ^= c->seed << 17; return c->seed >> 16; }

#define SPACES 12
#define GROUPS 3
#define FRAMES 9000
enum { SES, HYP, GLO, USR, KINDS };
static const u64 VA[KINDS] = { 0xfffff90000000000ul, 0xfffff70000000000ul, 0xfffffa8000000000ul, 0x0000000010000000ul };
static const int PAGES[KINDS] = { 512, 200, 512, 512 }, OWNERS[KINDS] = { GROUPS, SPACES, 1, SPACES };
#define SELF 0x1edul
static u64 dat[FRAMES]; static u32 id[FRAMES], refs[FRAMES], ro[FRAMES], ids = 1;                       /* the pages: what is in them, how often they are used, only to read */
static u32 root[SPACES], pt[KINDS][SPACES]; static u64 *pd[KINDS][SPACES]; static int pdi[KINDS];       /* the tables are such pages, too */
static u16 at[KINDS][SPACES][512]; static u8 perm[KINDS][SPACES][512]; static u32 seq[KINDS][SPACES][512], rec[KINDS][SPACES][512];
static u32 in[SPACES], slock[SPACES], state = 1;
static struct { u32 how, n; volatile u32 left; u64 va[64]; } rq;
static struct { u32 who, step, how, from, to; } h[KINDS][SPACES][512];

static int owner(int k, int s) { return k == SES ? s % GROUPS : k == GLO ? 0 : s; }
static void wrong(const char *s, int k, int o, int n, u64 a, u64 b)
{
    cpu *c = me(); if (inc(&wrong_n, 1) >= 12) return; lock(&printing);
    str("WRONG CPU "); dec(c->nr); str(": "); str(s); str(": kind "); dec(k); str(" owner "); dec(o); str(" page "); dec(n); str(", space "); dec(c->cur); str(": "); hex(a); str(" instead of "); hex(b); str(", step "); dec(c->step);
    str("\n   last change by CPU "); dec(h[k][o][n].who); str(" at its step "); dec(h[k][o][n].step); str(" how "); dec(h[k][o][n].how); str(" page "); dec(h[k][o][n].from); str(" -> "); dec(h[k][o][n].to); str(" rights "); dec(perm[k][o][n]); str(" table "); hex(((u64 *)P2V(dat[pt[k][o]]))[n]); str("\n"); unlock(&printing);
}
/* New content; several ways to write it. */
static void content(int d)
{
    static u8 src[4096] __attribute__((aligned(16))); u32 *q = P2V(dat[d]); u8 *c = (u8 *)q + 64; u32 v = ++ids * 2654435761u; id[d] = v;
    switch (rnd() & 3) {
    case 0: q[0] = v; c[0] = 0xb8; *(u32 *)(c + 1) = v; c[5] = 0xc3; for (int i = 2; i < 2 + CPUS; i++) q[i] = 0; break;
    case 1: { u64 n = 512; void *p = q; asm volatile("rep stosq" : "+D"(p), "+c"(n) : "a"(0ul) : "memory"); q[0] = v; c[0] = 0xb8; *(u32 *)(c + 1) = v; c[5] = 0xc3; break; }
    default: { u32 *w = (u32 *)src; w[0] = v; src[64] = 0xb8; *(u32 *)(src + 65) = v; src[69] = 0xc3; u64 n = rnd() & 1 ? 4096 : 128; void *p = q, *f = src; if (rnd() & 1) asm volatile("rep movsb" : "+D"(p), "+c"(n), "+S"(f) :: "memory"); else for (u64 i = 0; i < n / 8; i++) asm volatile("movnti %1, %0" : "=m"(((u64 *)q)[i]) : "r"(((u64 *)src)[i])); asm volatile("sfence" ::: "memory"); }
    }
}
static u32 words(int d) { volatile u32 *q = P2V(dat[d]); u32 s = 0; for (int i = 0; i < ncpu; i++) s = s * 31 + q[2 + i]; return s; }
static int frame(void) { for (;;) { int d = 1 + rnd() % (FRAMES - 1); if (!refs[d]) { refs[d] = 1; ro[d] = 0; return d; } } }
static void leave(int d) { if (--refs[d] == 0) content(d); }
static u64 pte(int k, int d, int p) { return d ? dat[d] | 1 | (p & 1 ? 2 : 0) | (p & 2 ? 0 : 1ul << 63) | (k == USR ? 4 : 0) | (k == GLO ? 0x100 : 0) : 0; }
static u64 rights(int k) { return k == USR ? 7 : 3; }

/* All CPUs that have these addresses forget them.  how: 0 these pages, 1 everything that is not global, 2 all */
static void forget(int how, int n, const u64 *va)
{
    if (how == 0) for (int i = 0; i < n; i++) invlpg(va[i]); else if (how == 1) { cpu *c = me(); lcr3(dat[V(root[c->cur])]); } else pge();
}
static u32 who(int k, int o) { u32 m = 0; if (k == GLO) return (1u << ncpu) - 1; if (k != SES) return V(in[o]); for (int s = o; s < SPACES; s += GROUPS) m |= V(in[s]); return m; }
static void tell(u32 m, int how, int n, const u64 *va)
{
    cpu *c = me(); int here = m >> c->nr & 1, first = rnd() & 1; m &= ~(1u << c->nr); if (here && first) forget(how, n, va);
    if (m) {
        rq.how = how; rq.n = n; for (int i = 0; i < n; i++) rq.va[i] = va[i]; { int b = 0; for (u32 x = m; x; x &= x - 1) b++; rq.left = b; } barrier(); c->done[CALLS]++;
        for (u32 x = m; x; x &= x - 1) { while (APIC(0x300) & 0x1000) pause(); APIC(0x310) = (u32)__builtin_ctz(x) << 24; APIC(0x300) = 0x4000 | 240; }
    }
    if (here && !first) forget(how, n, va);
    if (m) { u64 t = tsc(); int said = 0; while (rq.left) { pause(); if (!said && tsc() - t > 20000000000ul) { said = 1; lock(&printing); str("CPU "); dec(c->nr); str(" waits for "); dec(rq.left); str(" of "); hex(m); str("\n"); unlock(&printing); inc(&wrong_n, 1); } } }
}
extern char sc_plain[], sc_like[]; static volatile u64 last_rip, last_n; static volatile u32 pong, ping_mode; extern u64 (*sti_tests[])(void);
void trap(regs *r)
{
    cpu *c = me();
    if (r->vec == 240) { forget(rq.how, rq.n, rq.va); inc(&rq.left, -1); APIC(0xb0) = 0; return; }
    if (r->vec == 241) { c->done[TICKS]++; APIC(0x380) = 20000 + (rnd() & 0x3ffff); APIC(0xb0) = 0; return; }
    if (r->vec == 255) return; if (r->vec == 128 && !(r->cs & 3)) return; if (r->vec == 242 && c->nr) { pong++; APIC(0xb0) = 0; return; } if (r->vec == 242) { last_rip = r->rip; last_n++; APIC(0xb0) = 0; return; }
    if (r->cs & 3) { if (r->vec == 128) user_leave(0, r->rcx); if (r->vec == 14) { c->done[FAULTS]++; user_leave(1, r->rcx); } }
    if (r->vec == 14) {
        c->done[FAULTS]++;
        if (r->rip == (u64)fix_read) { r->rip = (u64)bad_read; return; } if (r->rip == (u64)fix_write) { r->rip = (u64)bad_write; return; }
        if (c->exec_va && r->rip == c->exec_va) { r->rip = (u64)bad_exec; r->rsp += 8; return; }
    }
    lock(&printing); str("TRAP "); dec(r->vec); str(" CPU "); dec(c->nr); str(" at "); hex(r->rip); str(" error "); hex(r->err); str(" address "); hex(rcr2()); str(" sp "); hex(r->rsp); str(" step "); dec(c->step); str("\nWINDOWS MEMORY TEST FAIL\n"); for (;;) outb(0xf4, 1);
}
static struct { u16 lo, sel; u8 ist, type; u16 mid; u32 hi, z; } idt[256];
static int kind(int *o, int *n) { int k = rnd() & 3; *n = rnd() % (rnd() & 1 ? 40 : PAGES[k]); *o = owner(k, me()->cur); return k; }

static void look(void)      /* one access to a page of the current space */
{
    cpu *c = me(); int o, n, k = kind(&o, &n), u = k == USR && (rnd() & 1), r, w = c->nr; u32 s = V(seq[k][o][n]); int d = V(at[k][o][n]), p = V(perm[k][o][n]); u32 i = V(id[d]); u64 va = VA[k] + n * PG, e, pa = dat[d]; u32 v = 0, x = 0; barrier();
#define SAME (!(s & 1) && (barrier(), V(seq[k][o][n]) == s))
    switch (rnd() % 8) {
    default: r = u ? user(0, (void *)va, &v) : try_read((void *)va, &v); if (!SAME) goto skip; if (r != !d) wrong("read, fault", k, o, n, r, !d); else if (d && v != i) wrong("read", k, o, n, v, i); c->done[READS]++; break;
    case 1: case 2: x = v = rnd(); r = u ? user(1, (void *)(va + 8 + w * 4), &v) : try_write((void *)(va + 8 + w * 4), v); e = V(((u64 *)P2V(dat[V(pt[k][o])]))[n]); v = V(((u32 *)P2V(pa))[2 + w]); if (!SAME) goto skip; if (r != (!d || !(p & 1))) wrong("write, fault", k, o, n, r, !d || !(p & 1)); else if (!r) { if (v != x) wrong("write", k, o, n, v, x); if ((e & 0x60) != 0x60) wrong("accessed, dirty", k, o, n, e, 0x60); } c->done[WRITES]++; break;
    case 3: case 4: case 5: V(c->exec_va) = va + 64; barrier(); r = u ? user(2, (void *)(va + 64), &v) : try_exec((void *)(va + 64), &v); barrier(); V(c->exec_va) = 0; if (!SAME) goto skip; if (r != !(d && (p & 2))) wrong("run, fault", k, o, n, r, !(d && (p & 2))); else if (d && (p & 2) && v != i) wrong("run", k, o, n, v, i); c->done[RUNS]++; break;
    }
    return;
skip: c->done[SKIPPED]++;
}
/* The page was in use until now with the entry @old: was something written to it without the mark "dirty"?  If it is in use again, the mark can be at @q: a CPU sets it before it writes, so it has to be read after the words. */
static void lost(int k, int o, int n, int d, u64 old, volatile u64 *q) { if (!(old & 1) || (old & 0x40) || ro[d]) return; u32 w = words(d); barrier(); if (w != rec[k][o][n] && !(q && (*q & 0x40))) wrong("written, not dirty", k, o, n, old, w); }
static void change(int m)   /* other pages, or none, somewhere: @m of them in the same table, and one call to the other CPUs */
{
    cpu *c = me(); int k = rnd() & 3, s = rnd() % SPACES, o, l = 0; if (rnd() & 1) s = c->cur; o = owner(k, s); static int nn[64], ds[64]; static u64 va[64], old[64]; u64 back[64]; int bn[64], bd[64], drop[64], nb = 0, nd = 0; (void)ds;
    lock(&big_lock);
    for (int i = 0; i < m; i++) {
        int n = rnd() % (rnd() & 1 ? 40 : PAGES[k]); if (V(seq[k][o][n]) & 1) continue; int was = at[k][o][n], p = rnd() & 3, d = 0, how = rnd() % 8; volatile u64 *q = (u64 *)P2V(dat[pt[k][o]]) + n; u64 e;
        if (how < 2 && was) { d = was; if (ro[d]) p &= 2; refs[d]++; } else if (how < 6) d = frame(); else if (how == 6) { for (int t = 0; t < 20 && !d; t++) { int x = 1 + rnd() % (FRAMES - 1); if (refs[x] && ro[x]) { d = x; refs[x]++; } } if (!d) { d = frame(); ro[d] = 1; } p &= 2; }
        V(seq[k][o][n])++; barrier(); e = pte(k, d, p); if (k != GLO && (in[s] >> c->nr & 1) && s == c->cur && (rnd() & 1)) q = (volatile u64 *)(0xffff000000000000ul | SELF << 39 | (((VA[k] + n * PG) >> 9) & 0x7ffffffff8ul));
        u64 w = xchgq(q, was && (rnd() & 1) ? 0 : e); if (!!(w & 1) != !!was || ((w ^ pte(k, was, perm[k][o][n])) & ~0x60ul)) wrong("the entry was", k, o, n, w, pte(k, was, perm[k][o][n]));
        h[k][o][n].who = c->nr; h[k][o][n].step = c->step; h[k][o][n].from = was; h[k][o][n].to = d; at[k][o][n] = d; perm[k][o][n] = p;
        if (was) { nn[l] = n; va[l] = VA[k] + n * PG + (rnd() & 0xfff); old[l] = w; drop[l] = was; back[l] = e; l++; h[k][o][n].how = 1; }
        else { if (d) rec[k][o][n] = words(d); h[k][o][n].how = 0; barrier(); V(seq[k][o][n])++; }
        c->done[CHANGES]++;
    }
    if (l) {
        int how = k == GLO ? (rnd() % 8 ? 0 : 2) : rnd() % 8 < 5 ? 0 : rnd() % 8 ? 1 : 2; asm volatile("lock orl $0, (%%rsp)" ::: "memory"); tell(who(k, o), how, l, va);
        for (int i = 0; i < l; i++) {
            int n = nn[i], d = at[k][o][n]; volatile u64 *q = (u64 *)P2V(dat[pt[k][o]]) + n; h[k][o][n].how += how << 4; lost(k, o, n, drop[i], old[i], drop[i] == d ? q : 0);     /* the new entry can be in use already */
            if (V(*q) == 0 && back[i]) { if (d) rec[k][o][n] = words(d); *q = back[i]; h[k][o][n].how |= 0x100; } else if (((*q ^ back[i]) & ~0x60ul) || (!d && *q)) wrong("the entry is now", k, o, n, *q, back[i]); else if (d && !ro[d]) rec[k][o][n] = V(*q) & 0x40 ? rec[k][o][n] : words(d);
            leave(drop[i]); barrier(); V(seq[k][o][n])++;
        }
    }
    (void)bn; (void)bd; (void)nb; (void)nd; unlock(&big_lock);
}
static void clean(void)     /* takes the marks "accessed" and "dirty" away, like a system that writes pages to its disk */
{
    cpu *c = me(); lock(&big_lock); int o, n, k = kind(&o, &n), d = at[k][o][n]; volatile u64 *q = (u64 *)P2V(dat[pt[k][o]]) + n; u64 va = VA[k] + n * PG, w; u32 v;
    if (d && !(V(seq[k][o][n]) & 1)) {
        V(seq[k][o][n])++; barrier(); do w = *q; while (!__sync_bool_compare_and_swap(q, w, w & ~0x60ul)); tell(who(k, o), k != GLO && (rnd() & 1) ? 1 : 0, 1, &va); lost(k, o, n, d, w, q);
        /* now it is written to the disk; everything from here on has to be marked again */
        rec[k][o][n] = words(d); if (V(*q) & 0x40) rec[k][o][n] = 0; barrier(); V(seq[k][o][n])++; u32 s = V(seq[k][o][n]); barrier();
        if (!try_read((void *)va, &v)) { w = *q; if (SAME && !(w & 0x20)) wrong("not accessed after a read", k, o, n, w, 0x20); } c->done[CLEANED]++;
    }
    unlock(&big_lock);
}
static void tables(void)    /* a whole table goes, and its pages are found by another one; the old one is used for something else */
{
    cpu *c = me(); int k = (int[]){ SES, HYP, USR }[rnd() % 3], s = rnd() & 1 ? c->cur : rnd() % SPACES, o = owner(k, s), was, now; lock(&big_lock); was = pt[k][o]; u64 *a = P2V(dat[was]), *b; static u64 e[512];
    for (int n = 0; n < 512; n++) V(seq[k][o][n])++; barrier(); V(pd[k][o][pdi[k]]) = 0; asm volatile("lock orl $0, (%%rsp)" ::: "memory"); tell(who(k, o), rnd() % 4 ? 1 : 2, 0, 0);
    for (int n = 0; n < 512; n++) { e[n] = xchgq(a + n, 0); int d = at[k][o][n]; if (n < PAGES[k]) { u64 x = pte(k, d, perm[k][o][n]); if ((e[n] ^ x) & ~0x60ul) wrong("the entry in the table was", k, o, n, e[n], x); if (d) lost(k, o, n, d, e[n], 0); } else if (e[n]) wrong("an entry", k, o, n, e[n], 0); }
    now = frame(); b = P2V(dat[now]); for (int n = 0; n < 512; n++) { int d = at[k][o][n]; b[n] = pte(k, d, perm[k][o][n]); if (d) rec[k][o][n] = words(d); }
    V(pt[k][o]) = now; barrier(); V(pd[k][o][pdi[k]]) = dat[now] | rights(k); leave(was); barrier(); for (int n = 0; n < 512; n++) V(seq[k][o][n])++; c->done[TABLES]++; unlock(&big_lock);
}
static void top(void)       /* a program ends, another one starts: the top table is another page, and the old one can be the next one's */
{
    int s = rnd() % SPACES; lock(&big_lock); lock(&slock[s]);
    if (!V(in[s])) { int was = root[s], now = frame(); u64 *a = P2V(dat[was]), *b = P2V(dat[now]); for (int i = 0; i < 512; i++) { b[i] = a[i]; } b[SELF] = dat[now] | 3 | 1ul << 63; root[s] = now; for (int i = 0; i < 512; i++) a[i] = 0; leave(was); me()->done[TOPS]++; }
    unlock(&slock[s]); unlock(&big_lock);
}
static void swap(void)      /* two programs end, and the new ones have the top tables of each other */
{
    int s = rnd() % SPACES, t = rnd() % SPACES; if (s == t) return; if (s > t) { int x = s; s = t; t = x; } lock(&big_lock); lock(&slock[s]); lock(&slock[t]);
    if (!V(in[s]) && !V(in[t])) { u64 *a = P2V(dat[root[s]]), *b = P2V(dat[root[t]]); for (int i = 0; i < 512; i++) if (i != SELF) { u64 x = a[i]; a[i] = b[i]; b[i] = x; } u32 x = root[s]; root[s] = root[t]; root[t] = x; me()->done[TOPS]++; }
    unlock(&slock[t]); unlock(&slock[s]); unlock(&big_lock);
}
static void go_to(int s)
{
    cpu *c = me(); int was = c->cur; if (s == was) { lcr3(dat[root[s]]); return; }
    lock(&slock[s]); set(&in[s], 1u << c->nr); unlock(&slock[s]); asm volatile("cli"); lcr3(dat[V(root[s])]); c->cur = s; asm volatile("sti"); clr(&in[was], 1u << c->nr); c->done[SWITCHES]++;
}
/* Two large pages of each session: swap them, or look */
static u64 *bigpd[GROUPS]; static u32 bigid[GROUPS][2], bigseq[GROUPS];
static void large(void)
{
    cpu *c = me(); int g = c->cur % GROUPS, w = rnd() & 1, r; u64 va = VA[SES] + (8ul << 21), a; u32 v, i, s;
    if (rnd() % 6 == 0) { lock(&big_lock); V(bigseq[g])++; barrier(); u64 x[2] = { va + (rnd() & 0x1fffff), va + 0x200000 + (rnd() & 0x1fffff) }, t = bigpd[g][8] & ~0x60ul; V(bigpd[g][8]) = bigpd[g][9] & ~0x60ul; V(bigpd[g][9]) = t; i = bigid[g][0]; bigid[g][0] = bigid[g][1]; bigid[g][1] = i; asm volatile("lock orl $0, (%%rsp)" ::: "memory"); tell(who(SES, g), rnd() % 3, 2, x); barrier(); V(bigseq[g])++; unlock(&big_lock); }
    s = V(bigseq[g]); i = V(bigid[g][w]); barrier(); a = va + w * 0x200000 + (rnd() % 512) * PG; r = try_read((void *)a, &v); if (!(s & 1) && V(bigseq[g]) == s && (r || v != i)) wrong("large page", SES, g, w, v, i);
    s = V(bigseq[g]); i = V(bigid[g][w]); barrier(); a = va + w * 0x200000 + (rnd() % 512) * PG + 64; V(c->exec_va) = a; barrier(); r = try_exec((void *)a, &v); barrier(); V(c->exec_va) = 0; if (!(s & 1) && V(bigseq[g]) == s && (r || v != i)) wrong("run in a large page", SES, g, w, v, i); c->done[LARGE]++;
}
static u64 arg(const char *cmd, char x, u64 d) { for (const char *q = cmd; q && *q; q++) if (q[0] == x && q[1] == '=') { d = 0; for (q += 2; *q >= '0' && *q <= '9'; q++) d = d * 10 + *q - '0'; break; } return d; }
static u64 steps, seed0;
static void cpu_start(int nr)
{
    cpu *c = &cpus[nr]; c->self = c; c->nr = nr; c->tss = c->t; c->ustack = 0x7ffffff0 - 256 * nr; c->seed = 88172645463325252ul ^ (seed0 * 8 + nr + 1) * 0x9e3779b97f4a7c15ul;
    u64 g = (u64)c, t = (u64)c->t; asm volatile("wrmsr" :: "c"(0xc0000101), "a"((u32)g), "d"((u32)(g >> 32)));
    u64 *g5 = &gdt[5 + 2 * nr]; g5[0] = 0x0000890000000067ul | (t & 0xffffff) << 16 | (t >> 24 & 0xff) << 56; g5[1] = t >> 32; asm volatile("ltr %w0" :: "r"(0x28 + 16 * nr));
    struct { u16 l; u64 b; } __attribute__((packed)) ip = { sizeof idt - 1, (u64)idt }; asm volatile("lidt %0" :: "m"(ip));
    for (int i = 0; i < 20; i++) rnd(); u32 lo, hi; asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0x1b)); asm volatile("wrmsr" :: "c"(0x1b), "a"(lo | 0x800), "d"(hi)); APIC(0xf0) = 0x1ff; APIC(0x80) = 0; APIC(0x350) = 0x10000; APIC(0x360) = 0x10000;
}
static void work(void)
{
    cpu *c = me(); c->cur = c->nr % SPACES; set(&in[c->cur], 1u << c->nr); lcr3(dat[root[c->cur]]); pge(); inc(&up, 1); while (!go) pause();
    asm volatile("sti"); APIC(0x3e0) = 3; APIC(0x320) = 241; APIC(0x380) = 100000;
    for (u64 i = 1; i <= steps && wrong_n < 12; i++) {
        c->step = i;
        switch (rnd() % 128) {
        case 0: case 1: case 2: case 3: go_to(rnd() % (rnd() & 1 ? 4 : SPACES)); break;
        case 4 ... 9: change(1); break; case 10: change(1 + rnd() % 30); break; case 11: clean(); break; case 12: if (rnd() % 4 == 0) tables(); break;
        case 13: if (rnd() % 4 == 0) { if (rnd() & 1) top(); else swap(); } break; case 14: case 15: large(); break; case 16: go_to(c->cur); break;
        default: look();
        }
        if (c->nr == 0 && i % 500000 == 0) { u64 d = 0, f = 0; for (int x = 0; x < ncpu; x++) d += cpus[x].step, f += cpus[x].done[FAULTS]; lock(&printing); dec(d); str(" steps, "); dec(f); str(" faults, "); dec(wrong_n); str(" wrong\n"); unlock(&printing); }
    }
    inc(&finished, 1);
}
void apmain(int nr) { cpu_start(nr); inc(&up, 1); asm volatile("sti"); for (;;) { if (ping_mode == 1) pause(); else asm volatile("hlt"); } }
void main(void)
{
    outb(0x21, 0xff); outb(0xa1, 0xff); outb(0x3f9, 0); outb(0x3fb, 0x80); outb(0x3f8, 1); outb(0x3f9, 0); outb(0x3fb, 3);
    static const u8 nr[26] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,128,240,241,255,242 };
    for (int i = 0; i < 26; i++) { u64 a = ((u64 *)vectors)[i]; int v = nr[i]; idt[v].lo = a; idt[v].sel = 8; idt[v].type = v == 128 ? 0xee : 0x8e; idt[v].mid = a >> 16; idt[v].hi = a >> 32; }
    extern u32 mbinfo; u32 *mi = P2V(mbinfo); const char *cmd = mi[0] & 4 ? P2V(mi[4]) : 0; seed0 = arg(cmd, 's', 1); int want = arg(cmd, 'c', 1); steps = arg(cmd, 'n', 2000) * 1000; cpu_start(0);
    str("\nWINDOWS MEMORY TEST, SEVERAL CPUS\n"); u64 next = 32ul << 20; for (int d = 0; d < FRAMES; d++) { dat[d] = next; next += PG; for (u64 *q = P2V(dat[d]), i = 0; i < 512; i++) q[i] = 0; content(d); } refs[0] = 1;
#define NEW ({ int d_ = frame(); for (u64 *q_ = P2V(dat[d_]), i_ = 0; i_ < 512; i_++) q_[i_] = 0; d_; })
    int us = NEW, ust = NEW, glo = NEW, ses[GROUPS]; for (u64 i = 0; i < (u64)(user_code_end - user_code); i++) ((u8 *)P2V(dat[us]))[i] = user_code[i];
    for (int g = 0; g < GROUPS; g++) ses[g] = NEW; for (int k = 0; k < KINDS; k++) pdi[k] = VA[k] >> 21 & 511; next = (next + 0x1fffff) & ~0x1ffffful;
    for (int k = 0; k < KINDS; k++) for (int o = 0; o < OWNERS[k]; o++) pt[k][o] = NEW;
    for (int g = 0; g < GROUPS; g++) { int d = NEW; u64 *a = P2V(dat[ses[g]]); a[VA[SES] >> 30 & 511] = dat[d] | 3; pd[SES][g] = P2V(dat[d]); pd[SES][g][pdi[SES]] = dat[pt[SES][g]] | 3; }
    { int d = NEW; u64 *a = P2V(dat[glo]); a[VA[GLO] >> 30 & 511] = dat[d] | 3; pd[GLO][0] = P2V(dat[d]); pd[GLO][0][pdi[GLO]] = dat[pt[GLO][0]] | 3; }
    for (int s = 0; s < SPACES; s++) {
        root[s] = NEW; int low = NEW, hyp = NEW, d = NEW, x = NEW, y = NEW; u64 *r = P2V(dat[root[s]]), *a; r[511] = pml4[511]; r[0] = dat[low] | 7; r[VA[HYP] >> 39 & 511] = dat[hyp] | 3; r[VA[SES] >> 39 & 511] = dat[ses[s % GROUPS]] | 3; r[VA[GLO] >> 39 & 511] = dat[glo] | 3; r[SELF] = dat[root[s]] | 3 | 1ul << 63;
        a = P2V(dat[hyp]); a[VA[HYP] >> 30 & 511] = dat[d] | 3; pd[HYP][s] = P2V(dat[d]); pd[HYP][s][pdi[HYP]] = dat[pt[HYP][s]] | 3;
        a = P2V(dat[low]); a[0] = dat[x] | 7; a[1] = dat[y] | 7; pd[USR][s] = P2V(dat[x]); pd[USR][s][pdi[USR]] = dat[pt[USR][s]] | 7;
        int z = NEW; ((u64 *)P2V(dat[y]))[511] = dat[z] | 7; ((u64 *)P2V(dat[z]))[510] = dat[us] | 5; ((u64 *)P2V(dat[z]))[511] = dat[ust] | 7;
    }
    for (int g = 0; g < GROUPS; g++) { bigpd[g] = pd[SES][g]; for (int w = 0; w < 2; w++) { u64 p = next; next += 0x200000; bigid[g][w] = ++ids * 2654435761u; for (int i = 0; i < 512; i++) { u32 *q = P2V(p + i * PG); u8 *c = (u8 *)q + 64; q[0] = bigid[g][w]; c[0] = 0xb8; *(u32 *)(c + 1) = bigid[g][w]; c[5] = 0xc3; } bigpd[g][8 + w] = p | 0x83; } }
    if (want > 1) {
        for (u64 i = 0; i < (u64)(tramp_end - tramp); i++) ((u8 *)P2V(0x8000))[i] = tramp[i]; APIC(0x300) = 0xc4500; for (volatile int i = 0; i < 3000000; i++); APIC(0x300) = 0xc4608; for (volatile int i = 0; i < 300000; i++); APIC(0x300) = 0xc4608;
        u64 t = tsc(); while (up < (u32)want && tsc() - t < 60000000000ul) pause(); if (up < (u32)want) { str("only "); dec(up); str(" CPUs\nWINDOWS MEMORY TEST FAIL\n"); for (;;) outb(0xf4, 1); }
    }
    {   /* What do single things cost?  Steps of the time stamp counter. */
        static u8 fx[1024] __attribute__((aligned(64))); u64 t0, t1, base; u32 lo, hi; volatile u64 *va; set(&in[0], 1); lcr3(dat[root[0]]); asm volatile("movq %%cr4, %%rax; orq $0x50000, %%rax; movq %%rax, %%cr4" ::: "rax"); asm volatile("xsetbv" :: "c"(0), "a"(7), "d"(0)); (void)va; asm volatile("sti");
        t0 = tsc(); for (int i = 0; i < 100000; i++) asm volatile("" ::: "memory"); base = tsc() - t0;
#define COST(name, n, ...) do { t0 = tsc(); for (int i = 0; i < (n); i++) { __VA_ARGS__; } t1 = tsc() - t0; str(name); for (int x_ = sizeof(name); x_ < 34; x_++) str(" "); dec((t1 - base * (n) / 100000) / (n)); str("\n"); } while (0)
        for (int round = 0; round < 3000; round++) for (int i = 0; sti_tests[i]; i++) { u64 n = last_n, want = sti_tests[i](); if (last_n != n + 1 || last_rip != want) { static int said; if (said++ < 8) { str("WRONG: interrupt after STI, test "); dec(i); str(" round "); dec(round); str(": "); dec(last_n - n); str(" at "); hex(last_rip); str(" instead of "); hex(want); str("\n"); } } }
        str("STI is tested\n");
        { u64 only = arg(cmd, 'i', 0); if (only == 1) COST("invlpg", 20000000, invlpg(VA[USR] + (i & 63) * PG)); if (only == 5 || only == 6) { u64 e = (u64)(only == 6 ? sc_like : sc_plain), g = (u64)&cpus[0]; u32 v = 60000000; asm volatile("wrmsr" :: "c"(0xc0000081), "a"(0), "d"(0x00100008)); asm volatile("wrmsr" :: "c"(0xc0000082), "a"((u32)e), "d"((u32)(e >> 32))); asm volatile("wrmsr" :: "c"(0xc0000084), "a"(0x4700), "d"(0)); asm volatile("rdmsr; orl $1, %%eax; wrmsr" :: "c"(0xc0000080) : "rax", "rdx"); asm volatile("wrmsr" :: "c"(0xc0000102), "a"((u32)g), "d"((u32)(g >> 32))); user(3, 0, &v); } if (only == 7) COST("cr8 up and down", 60000000, asm volatile("movq %0, %%cr8; movq %1, %%cr8" :: "r"(2ul), "r"(0ul))); if (only == 8) { u32 v; COST("a page fault", 20000000, try_read((void *)0xfffff80000000000ul, &v)); } if (only == 9) COST("int 0x80 as kernel (iretq)", 20000000, asm volatile("int $0x80" ::: "memory"));
        if (only >= 7 && only <= 9) asm volatile("xsave64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"); if (only == 7) COST("xrstor", 40000000, asm volatile("xrstor64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory")); if (only == 8) COST("xsave", 60000000, asm volatile("xsave64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"));
        if (only == 9) COST("xsaveopt", 60000000, asm volatile("xsaveopt64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"));
        if (only == 2) COST("cli, sti", 40000000, asm volatile("cli; sti")); if (only == 3) COST("an interrupt for itself", 4000000, { APIC(0x300) = 0x44000 | 242; asm volatile("nop; nop; nop"); }); if (only == 4) COST("invlpg of the kernel", 20000000, invlpg(VA[GLO] + (i & 63) * PG)); if (only) for (;;) outb(0xf4, 0); }
        { extern u8 fn_in[], fn_over[], fn_fall[], fn_jump[], fn_loop_in[], fn_loop_over[], fn_loop_pages[];
#define FN(f) asm volatile("call " #f ::: "rax", "rcx", "memory", "cc")
            for (int k = 0; k < 2; k++) {
            COST("call of a function", 200000, FN(fn_in)); COST("the same through another page", 200000, FN(fn_jump)); COST("an instruction in two pages", 200000, FN(fn_over)); COST("a function in two pages", 200000, FN(fn_fall));
            COST("100 rounds in one page", 20000, FN(fn_loop_in)); COST("100 rounds in two pages (1)", 20000, FN(fn_loop_over)); COST("100 rounds in two pages (2)", 20000, FN(fn_loop_pages)); } if (arg(cmd, 'j', 0)) goto costs_done; }
        COST("pause", 20000, pause()); COST("sti; nop; nop", 20000, asm volatile("sti; nop; nop")); COST("cli", 20000, asm volatile("cli")); asm volatile("sti");
        COST("xsave (7)", 20000, asm volatile("xsave64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"));
        COST("xsaveopt (7)", 20000, asm volatile("xsaveopt64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"));
        COST("xrstor (7)", 20000, asm volatile("xrstor64 (%0)" :: "r"(fx), "a"(7), "d"(0) : "memory"));
        COST("fxsave", 20000, asm volatile("fxsave64 (%0)" :: "r"(fx) : "memory"));
        COST("xgetbv (1)", 20000, asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(1)));
        COST("wrmsr KERNEL_GS_BASE", 20000, asm volatile("wrmsr" :: "c"(0xc0000102), "a"(i), "d"(0)));
        COST("wrmsr FS_BASE", 20000, asm volatile("wrmsr" :: "c"(0xc0000100), "a"(i), "d"(0)));
        COST("wrgsbase, rdgsbase", 20000, { u64 g; asm volatile("rdgsbase %0; wrgsbase %0" : "=r"(g)); });
        COST("rdmsr APIC base", 20000, asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0x1b)));
        COST("swapgs twice", 20000, asm volatile("cli; swapgs; swapgs; sti"));
        COST("rdtsc", 20000, tsc()); COST("rdtscp", 20000, asm volatile("rdtscp" : "=a"(lo), "=d"(hi) :: "rcx"));
        COST("cli, sti", 20000, asm volatile("cli; sti")); COST("pushf, popf", 20000, asm volatile("pushfq; popfq" ::: "memory", "cc"));
        COST("cr8 up and down", 20000, asm volatile("movq %0, %%cr8; movq %1, %%cr8" :: "r"(2ul), "r"(0ul)));
        COST("read cr8", 20000, { u64 g; asm volatile("movq %%cr8, %0" : "=r"(g)); });
        COST("int 0x80 as kernel (iretq)", 20000, asm volatile("int $0x80" ::: "memory"));
        { u32 v = 1; COST("to a program and back", 20000, user(0, (void *)0x7fffe000ul, &v)); }
        for (int k = 0; k < 2; k++) { u64 e = (u64)(k ? sc_like : sc_plain), g = (u64)&cpus[0]; u32 v = 20000; asm volatile("wrmsr" :: "c"(0xc0000081), "a"(0), "d"(0x00100008)); asm volatile("wrmsr" :: "c"(0xc0000082), "a"((u32)e), "d"((u32)(e >> 32))); asm volatile("wrmsr" :: "c"(0xc0000084), "a"(0x4700), "d"(0)); asm volatile("rdmsr; orl $1, %%eax; wrmsr" :: "c"(0xc0000080) : "rax", "rdx");
            asm volatile("wrmsr" :: "c"(0xc0000102), "a"((u32)g), "d"((u32)(g >> 32))); t0 = tsc(); user(3, 0, &v); t1 = tsc() - t0; str(k ? "a system call like in Windows     " : "syscall, sysret                  "); dec(t1 / 20000); str("\n"); }
        COST("invlpg", 20000, invlpg(VA[USR] + (i & 63) * PG)); COST("the same cr3", 20000, lcr3(dat[root[0]])); COST("cr4.pge off and on", 2000, pge());
        COST("out 0x80", 20000, outb(0x80, i)); COST("in 0x80", 20000, inb(0x80)); COST("in 0x1f7 (disk)", 20000, inb(0x1f7)); COST("in 0x608 (timer)", 20000, { u32 x; asm volatile("inl %%dx, %0" : "=a"(x) : "d"(0x608)); });
        COST("read the APIC (id)", 20000, APIC(0x20)); COST("write the APIC (EOI)", 20000, APIC(0xb0) = 0); COST("an interrupt for itself", 20000, { APIC(0x300) = 0x44000 | 242; for (int z = 0; z < 4; z++) pause(); });
        if (want > 1) {
            for (u64 i = 0; i < (u64)(tramp_end - tramp); i++) ((u8 *)P2V(0x8000))[i] = tramp[i]; APIC(0x300) = 0xc4500; for (volatile int i = 0; i < 3000000; i++); APIC(0x300) = 0xc4608; for (volatile int i = 0; i < 300000; i++); APIC(0x300) = 0xc4608; while (up < 2) pause();
            COST("IPI to a CPU in HLT and answer", 20000, { u32 n = pong; APIC(0x310) = 1u << 24; APIC(0x300) = 0x4000 | 242; while (pong == n) asm volatile("" ::: "memory"); });
            ping_mode = 1; APIC(0x310) = 1u << 24; APIC(0x300) = 0x4000 | 242;
            COST("IPI to a CPU that works, and answer", 20000, { u32 n = pong; APIC(0x310) = 1u << 24; APIC(0x300) = 0x4000 | 242; while (pong == n) asm volatile("" ::: "memory"); });
        }
        COST("cpuid", 20000, asm volatile("cpuid" : "=a"(lo) : "a"(1), "c"(0) : "rbx", "rdx"));
        COST("lock cmpxchg16b", 20000, asm volatile("lock cmpxchg16b (%0)" :: "r"(fx), "a"(0), "b"(0), "c"(0), "d"(0) : "memory", "cc"));
        COST("lock xadd", 20000, inc((u32 *)fx, 1)); COST("4 KB of zeros (stosq)", 5000, { u64 n = 512; void *p = P2V(dat[5]); asm volatile("rep stosq" : "+D"(p), "+c"(n) : "a"(0ul) : "memory"); });
        COST("4 KB copied (movsq)", 5000, { u64 n = 512; void *p = P2V(dat[5]); void *q = P2V(dat[6]); asm volatile("rep movsq" : "+D"(p), "+S"(q), "+c"(n) :: "memory"); });
        COST("a page fault", 20000, { u32 v; try_read((void *)0xfffff80000000000ul, &v); }); COST("verw, lfence", 20000, asm volatile("lfence")); COST("sidt", 20000, { u8 z[16]; asm volatile("sidt %0" : "=m"(z)); });
        COST("mov to ds, es", 20000, asm volatile("movw %%ax, %%ds; movw %%ax, %%es" :: "a"(16))); COST("mov to dr7", 20000, { u64 g = 0x400; asm volatile("movq %0, %%dr7" :: "r"(g)); }); COST("mov from dr7", 20000, { u64 g; asm volatile("movq %%dr7, %0" : "=r"(g)); });
        COST("ltr, lldt 0", 20000, asm volatile("lldt %%ax" :: "a"(0)));
costs_done:
        str("WINDOWS MEMORY TEST PASS\n"); for (;;) { outb(0xf4, 0); asm volatile("cli; hlt"); }
    }
    ncpu = want; dec(ncpu); str(" CPUs\n"); u32 n = up; go = 1; (void)n; work(); while (finished < (u32)ncpu) pause();
    u64 sum[DONE] = { 0 }; for (int x = 0; x < ncpu; x++) for (int i = 0; i < DONE; i++) sum[i] += cpus[x].done[i];
    static const char *n_[DONE] = { "reads ", ", writes ", ", runs ", ", changes ", ", cleaned ", ", tables ", ", switches ", ", top tables ", ", not compared ", ", faults ", ", calls ", ", ticks ", ", large ", ", kept " }; for (int i = 0; i < DONE - 1; i++) { str(n_[i]); dec(sum[i]); }
    str(wrong_n ? "\nWINDOWS MEMORY TEST FAIL\n" : "\nWINDOWS MEMORY TEST PASS\n"); for (;;) { outb(0xf4, wrong_n != 0); asm volatile("cli; hlt"); }
}
