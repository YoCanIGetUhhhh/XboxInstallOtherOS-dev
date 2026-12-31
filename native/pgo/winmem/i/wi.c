/* wi.c : the functions of gen.py under a storm of interrupts, in programs (ring 3) and in the kernel, with several CPUs: other threads, pages that are
   not there for a moment, code that is written again, everything forgotten.  They must do the same as on a real CPU without all that (ref.S).
   s=seed c=CPUs n=functions for each CPU, in thousands t=longest time between two interrupts, in us; w=what the interrupts do (bits, see below) */
#include "common.h"
#define BASE 0xffffffff80000000ul
#define P2V(p) ((void *)(BASE + (u64)(p)))
#define V2P(v) ((u64)(v) - BASE)
#define PG 4096ul
#define APIC(r) (*(volatile u32 *)(0xfffffffffee00000ul + (r)))
#define V(x) (*(volatile typeof(x) *)&(x))
static inline void barrier(void) { asm volatile("" ::: "memory"); }
static inline void outb(u16 p, u8 v) { asm volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; asm volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void invlpg(u64 a) { asm volatile("invlpg (%0)" :: "r"(a) : "memory"); }
static inline void lcr3(u64 a) { asm volatile("movq %0, %%cr3" :: "r"(a) : "memory"); }
static inline u64 rcr3(void) { u64 v; asm volatile("movq %%cr3, %0" : "=r"(v)); return v; }
static inline u64 rcr2(void) { u64 v; asm volatile("movq %%cr2, %0" : "=r"(v)); return v; }
static inline u64 rcr8(void) { u64 v; asm volatile("movq %%cr8, %0" : "=r"(v)); return v; }
static inline void wcr8(u64 v) { asm volatile("movq %0, %%cr8" :: "r"(v) : "memory"); }
static inline u64 tsc(void) { u32 a, d; asm volatile("rdtsc" : "=a"(a), "=d"(d)); return (u64)d << 32 | a; }
static inline void pause(void) { asm volatile("pause" ::: "memory"); }
static inline u32 xchg(volatile u32 *p, u32 v) { asm volatile("xchgl %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
static inline u32 inc(volatile u32 *p, u32 v) { asm volatile("lock xaddl %0, %1" : "+r"(v), "+m"(*p) :: "memory"); return v; }
static void lock(volatile u32 *l) { while (xchg(l, 1)) while (*l) pause(); }
static void unlock(volatile u32 *l) { barrier(); *l = 0; }
static void pge(void) { u64 c; asm volatile("movq %%cr4, %0; movq %0, %%rcx; andq $~0x80, %%rcx; movq %%rcx, %%cr4; movq %0, %%cr4" : "=&r"(c) :: "rcx", "memory"); }
static void put(char c) { if (c == '\n') put('\r'); while (!(inb(0x3fd) & 0x20)); outb(0x3f8, c); }
static void str(const char *s) { while (*s) put(*s++); }
static void hex(u64 v) { char b[17]; int i = 16; b[16] = 0; do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); str(b + i); }
static void dec(u64 v) { char b[21]; int i = 20; b[20] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); str(b + i); }
typedef struct { u8 xmm[96]; u64 mxcsr, pad[3]; u64 r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax, vec, err, rip, cs, fl, rsp, ss; } regs;
extern char vectors[], tramp[], tramp_end[], _end[], code_start[], code_end[]; extern u64 gdt[], pml4[], pdpt[], fcount, ftab[], ref[]; extern u32 mbinfo;

#define CPUS 8
#define THREADS 4
#define DATAV 0x40000000ul      /* two pages for the numbers and one for the stack of each thread, for programs */
#define CODEV 0x50000000ul      /* the functions, once more for each CPU: 16 MB */
enum { TICKS, SWITCHES, FAULTS, WRITTEN, FORGOTTEN, CALLS, LEVELS, DPCS, DONE };
enum { W_SWITCH = 1, W_PAGES = 2, W_CODE = 4, W_WRITE = 8, W_FORGET = 16, W_CALL = 32, W_LEVEL = 64 };
typedef struct thread { regs *sp; int nr, program; u64 count, seed; u32 f, s; u8 *kstack; u8 fx[832 + 64] __attribute__((aligned(64))); } thread;
typedef struct cpu { struct cpu *self; u64 stack; u8 *tss; u64 seed, done[DONE]; int nr, cur, level; volatile int dpc; thread t[THREADS]; u8 tssm[128] __attribute__((aligned(16))); u64 *dpt, *cpt[4]; } cpu;
static cpu cpus[CPUS]; static u8 kstacks[CPUS][THREADS][8192] __attribute__((aligned(4096))), rstacks[CPUS][THREADS][8192] __attribute__((aligned(4096)));
static int ncpu = 1, npages; static volatile u32 up = 1, go, finished, printing, wrong_n; static u64 steps, seed0, what, longest;
static inline cpu *me(void) { cpu *c; asm("movq %%gs:0, %0" : "=r"(c)); return c; }
static u32 rnd(void) { cpu *c = me(); c->seed ^= c->seed << 13; c->seed ^= c->seed >> 7; c->seed ^= c->seed << 17; return c->seed >> 16; }
static u64 next = 32ul << 20; static u64 page(void) { u64 p = PG; asm volatile("lock xaddq %0, %1" : "+r"(p), "+m"(next) :: "memory"); for (u64 *q = P2V(p), i = 0; i < 512; i++) q[i] = 0; return p; }

/* ---- the threads: they only use general registers besides the functions */
static u64 call(u64 op, u64 a, u64 b, u64 c) { u64 r; asm volatile("int $0x80" : "=a"(r) : "a"(op), "D"(a), "S"(b), "d"(c) : "memory"); return r; }
static void __attribute__((noinline)) go_f(u64 f, u8 *b) { asm volatile("call *%0" : "+a"(f), "+D"(b) :: "rcx", "rdx", "rsi", "r8", "r9", "r10", "r11", "memory", "cc"); }
static void run(thread *t, cpu *c)
{
    u8 *b = (u8 *)(DATAV + c->nr * 0x100000ul + t->nr * 0x4000ul + BUF); u64 x = t->seed;
    for (;;) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17; u32 f = (x >> 20) % fcount, s = (x >> 60) % SEEDS; V(t->f) = f; V(t->s) = s;
        fill(b, f, s); int level = !t->program && (what & W_LEVEL) && (x >> 50) % 4 == 0;
        int before = 0; if (level) { wcr8(2); before = V(c->dpc); if (x >> 49 & 1) { APIC(0x300) = 0x44000 | 47; } }     /* no other thread at this level */
        go_f(CODEV + c->nr * 0x1000000ul + (ftab[f] - (u64)code_start), b);
        if (level) { int d = V(c->dpc) - before, l = rcr8(); if (d || l != 2) call(3, d, l, 0); wcr8(0); if (x >> 49 & 1) { asm volatile("nop; nop; nop; nop" ::: "memory"); for (int i = 0; i < 3 && V(c->dpc) == before; i++) asm volatile("nop" ::: "memory"); if (V(c->dpc) == before) call(3, 100, 0, 0); } }
        u64 h = hash(b, SCR, END); if (h != ref[f * SEEDS + s]) call(1, h, 0, 0);
        if (!(++t->count & 63)) call(2, 0, 0, 0);
    }
}
static regs *change(cpu *c, regs *r)        /* the next thread, with its vectors */
{
    thread *a = &c->t[c->cur], *b; int n = rnd() % THREADS; if (n == c->cur) return r; b = &c->t[n]; a->sp = r; u32 m = 7, inuse, hi;
    switch (rnd() % 3) {
    case 0: asm volatile("xsave64 (%0)" :: "r"(a->fx), "a"(7), "d"(0) : "memory"); break;
    case 1: asm volatile("xsaveopt64 (%0)" :: "r"(a->fx), "a"(7), "d"(0) : "memory"); break;
    default: asm volatile("xgetbv" : "=a"(inuse), "=d"(hi) : "c"(1)); m = inuse | 3; asm volatile("xsaveopt64 (%0)" :: "r"(a->fx), "a"(m), "d"(0) : "memory"); *(u64 *)(a->fx + 512) &= m;
    }
    c->cur = n; *(u64 *)(c->tss + 4) = (u64)b->kstack + 8192; asm volatile("xrstor64 (%0)" :: "r"(b->fx), "a"(7), "d"(0) : "memory"); c->done[SWITCHES]++; return b->sp;
}
static u64 *place(cpu *c, u64 va)
{
    u64 d = va - (DATAV + c->nr * 0x100000ul), o = va - (CODEV + c->nr * 0x1000000ul);
    if (d < THREADS * 0x4000ul) return &c->dpt[d >> 12]; if (o < npages * PG) return &c->cpt[o >> 21][o >> 12 & 511]; return 0;
}
static void hide(cpu *c, u64 va) { u64 *q = place(c, va); if (q && (*q & 1)) { *q &= ~1ul; if (rnd() & 1) *q &= ~0x60ul; if (rnd() % 8) invlpg(va); else lcr3(rcr3()); } }
static void say(cpu *c, regs *r) { thread *t = &c->t[c->cur]; str(" CPU "); dec(c->nr); str(" thread "); dec(t->nr); str(t->program ? " (program)" : " (kernel)"); str(" function "); dec(t->f); str(" seed "); dec(t->s); str(" ticks "); dec(c->done[TICKS]); }
static void tick(cpu *c) { u32 l = rnd() % 16 ? longest : 20; APIC(0x380) = 500 + rnd() % (l * 1000); }
regs *trap(regs *r)
{
    cpu *c = me(); thread *t = &c->t[c->cur];
    switch (r->vec) {
    case 241: {
        c->done[TICKS]++; APIC(0xb0) = 0; int high = rcr8() >= 2; u32 x = rnd();
        if ((what & W_FORGET) && x % 16 == 0) { c->done[FORGOTTEN]++; if (x & 0x100) lcr3(rcr3()); else pge(); }
        if ((what & W_PAGES) && x % 3 == 0) hide(c, DATAV + c->nr * 0x100000ul + rnd() % THREADS * 0x4000ul + rnd() % 3 * PG);
        if ((what & W_CODE) && (x >> 8) % 4 == 0) hide(c, x & 0x10000 ? (CODEV + c->nr * 0x1000000ul + (ftab[t->f] - (u64)code_start) + rnd() % 2 * PG) & ~0xffful : CODEV + c->nr * 0x1000000ul + rnd() % npages * PG);
        if ((what & W_WRITE) && (x >> 16) % 64 == 0) { u64 *q = (u64 *)(((ftab[x >> 24 & 1 ? t->f : rnd() % fcount]) & ~7ul) + rnd() % 64 * 8); if ((char *)q < code_end) { asm volatile("lock orq $0, (%0)" :: "r"(q) : "memory"); } c->done[WRITTEN]++; }
        if ((what & W_CALL) && ncpu > 1 && (x >> 12) % 16 == 0) { while (APIC(0x300) & 0x1000) pause(); APIC(0x310) = (rnd() % ncpu) << 24; APIC(0x300) = 0x4000 | 240; }
        tick(c); if ((what & W_SWITCH) && !high && (x >> 4 & 1)) r = change(c, r); return r;
    }
    case 47: { int l = rcr8(); if (l >= 2) { lock(&printing); str("WRONG: an interrupt of level 2 at level "); dec(l); say(c, r); str("\n"); unlock(&printing); inc(&wrong_n, 1); } c->dpc++; c->done[DPCS]++; APIC(0xb0) = 0; return r; }
    case 240: c->done[CALLS]++; APIC(0xb0) = 0; if (what & W_SWITCH) if (rcr8() < 2) r = change(c, r); return r;
    case 255: return r;
    case 14: { u64 *q = place(c, rcr2()); if (q) { c->done[FAULTS]++; *q |= 1; return r; } break; }
    case 128:
        if (r->rax == 1) {
            if (inc(&wrong_n, 1) < 12) { u8 *b = (u8 *)(DATAV + c->nr * 0x100000ul + t->nr * 0x4000ul + BUF); for (int i = 0; i < 2; i++) *place(c, (u64)b + i * PG) |= 1; lock(&printing); str("WRONG"); say(c, r); str(": "); hex(r->rdi); str(" instead of "); hex(ref[t->f * SEEDS + t->s]); str("\n"); if (wrong_n < 4) for (int i = SCR; i < END; i += 64) { str("PART "); dec(i); str(" "); hex(hash(b, i, i + 64 < END ? i + 64 : END)); for (int k = 0; k < 64; k += 8) { str(" "); hex(*(u64 *)(b + i + k)); } str("\n"); } unlock(&printing); }
        } else if (r->rax == 2) {
            u64 n = 0; for (int i = 0; i < THREADS; i++) n += c->t[i].count; if (n >= steps || wrong_n >= 12) { static u32 said[CPUS]; if (!said[c->nr]) { said[c->nr] = 1; inc(&finished, 1); } }
            if (c->nr == 0 && finished >= (u32)ncpu) {
                u64 sum[DONE] = { 0 }; n = 0; for (int x = 0; x < ncpu; x++) { for (int i = 0; i < DONE; i++) sum[i] += cpus[x].done[i]; for (int i = 0; i < THREADS; i++) n += cpus[x].t[i].count; }
                static const char *n_[DONE] = { ", ticks ", ", other threads ", ", faults ", ", code written ", ", forgotten ", ", calls ", ", levels ", ", interrupts of level 2: " }; lock(&printing); str("functions "); dec(n); for (int i = 0; i < DONE; i++) { str(n_[i]); dec(sum[i]); }
                str(wrong_n ? "\nWINDOWS INTERRUPT TEST FAIL\n" : "\nWINDOWS INTERRUPT TEST PASS\n"); for (;;) outb(0xf4, wrong_n != 0);
            }
        } else if (r->rax == 3 && inc(&wrong_n, 1) < 12) { lock(&printing); str(r->rdi == 100 ? "WRONG: the interrupt of level 2 did not come" : "WRONG: level 2: interrupts "); if (r->rdi != 100) { dec(r->rdi); str(" level "); dec(r->rsi); } say(c, r); str("\n"); unlock(&printing); }
        return r;
    }
    lock(&printing); str("TRAP "); dec(r->vec); str(" at "); hex(r->rip); str(" error "); hex(r->err); str(" address "); hex(rcr2()); str(" sp "); hex(r->rsp); say(c, r); if (r->rip - (CODEV + c->nr * 0x1000000ul) < 0x1000000ul) { str(" offset "); hex(r->rip - (CODEV + c->nr * 0x1000000ul)); } str("\nWINDOWS INTERRUPT TEST FAIL\n"); for (;;) outb(0xf4, 1);
}
static struct { u16 lo, sel; u8 ist, type; u16 mid; u32 hi, z; } idt[256];
static u64 arg(const char *cmd, char x, u64 d) { for (const char *q = cmd; q && *q; q++) if (q[0] == x && q[1] == '=') { d = 0; for (q += 2; *q >= '0' && *q <= '9'; q++) d = d * 10 + *q - '0'; break; } return d; }
static void cpu_start(int nr)
{
    cpu *c = &cpus[nr]; c->self = c; c->nr = nr; c->tss = c->tssm; c->seed = 88172645463325252ul ^ (seed0 * 8 + nr + 1) * 0x9e3779b97f4a7c15ul;
    u64 g = (u64)c, t = (u64)c->tssm, v; asm volatile("wrmsr" :: "c"(0xc0000101), "a"((u32)g), "d"((u32)(g >> 32)));
    u64 *g5 = &gdt[5 + 2 * nr]; g5[0] = 0x0000890000000067ul | (t & 0xffffff) << 16 | (t >> 24 & 0xff) << 56; g5[1] = t >> 32; asm volatile("ltr %w0" :: "r"(0x28 + 16 * nr));
    struct { u16 l; u64 b; } __attribute__((packed)) ip = { sizeof idt - 1, (u64)idt }; asm volatile("lidt %0" :: "m"(ip)); asm volatile("movq %%cr4, %0; orq $0x40000, %0; movq %0, %%cr4" : "=r"(v)); asm volatile("xsetbv" :: "c"(0), "a"(7), "d"(0)); asm volatile("fninit; ldmxcsr mx(%rip)");
    for (int i = 0; i < 20; i++) rnd(); u32 lo, hi; asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0x1b)); asm volatile("wrmsr" :: "c"(0x1b), "a"(lo | 0x800), "d"(hi)); APIC(0xf0) = 0x1ff; APIC(0x80) = 0; APIC(0x350) = 0x10000; APIC(0x360) = 0x10000;
}
static void work(void)
{
    cpu *c = me(); c->dpt = P2V(page());
    for (int i = 0; i < THREADS; i++) {
        thread *t = &c->t[i]; t->nr = i; t->program = i & 1; t->seed = ((u64)rnd() << 32 | rnd()) | 1; t->kstack = kstacks[c->nr][i]; asm volatile("xsave64 (%0)" :: "r"(t->fx), "a"(7), "d"(0) : "memory");
        for (int k = 0; k < 3; k++) c->dpt[i * 4 + k] = page() | 7 | 1ul << 63;
        regs *r = (regs *)(t->kstack + 8192) - 1; if (!t->program) r = (regs *)(rstacks[c->nr][i] + 8192 - 256) - 1; r = (regs *)((u64)r & ~15ul); r->mxcsr = 0x1f80; r->rip = (u64)run; r->fl = 0x202; r->rdi = (u64)t; r->rsi = (u64)c; r->cs = t->program ? 0x23 : 8; r->ss = t->program ? 0x1b : 16; r->rsp = t->program ? DATAV + c->nr * 0x100000ul + i * 0x4000ul + 3 * PG - 8 : (u64)rstacks[c->nr][i] + 8192 - 8; t->sp = r;
    }
    ((u64 *)P2V(((u64 *)P2V(((u64 *)P2V(V2P(pdpt)))[1] & ~0xffful))[0] & ~0xffful))[0] |= 0; /* the tables are there */
    u64 *pd = P2V(pdpt[1] & ~0xffful); pd[(DATAV + c->nr * 0x100000ul) >> 21 & 511] |= 0; u64 *l = P2V(pd[DATAV >> 21 & 511] & ~0xffful); (void)l;
    lock(&printing); { u64 va = DATAV + c->nr * 0x100000ul; u64 *e = &pd[va >> 21 & 511]; if (!*e) *e = page() | 7; u64 *m = P2V(*e & ~0xffful); for (int k = 0; k < THREADS * 4; k++) m[(va >> 12 & 511) + k] = c->dpt[k]; c->dpt = &m[va >> 12 & 511]; }
    for (int k = 0; k < (npages + 511) / 512; k++) { u64 *m = P2V(page()); for (int i = 0; i < 512 && k * 512 + i < npages; i++) m[i] = V2P(code_start) + (k * 512 + i) * PG | 5; c->cpt[k] = m; pd[(CODEV + c->nr * 0x1000000ul >> 21 & 511) + k] = V2P(m) | 7; }
    unlock(&printing); lcr3(rcr3()); inc(&up, 1); while (!go) pause();
    c->cur = 0; *(u64 *)(c->tss + 4) = (u64)c->t[0].kstack + 8192; asm volatile("xrstor64 (%0)" :: "r"(c->t[0].fx), "a"(7), "d"(0) : "memory");
    APIC(0x3e0) = 11; APIC(0x320) = 241; tick(c); asm volatile("movq %0, %%rsp; ldmxcsr 0x60(%%rsp); addq $0x80, %%rsp; popq %%r15; popq %%r14; popq %%r13; popq %%r12; popq %%r11; popq %%r10; popq %%r9; popq %%r8; popq %%rdi; popq %%rsi; popq %%rbp; popq %%rbx; popq %%rdx; popq %%rcx; popq %%rax; addq $16, %%rsp; iretq" :: "r"(c->t[0].sp));
}
void apmain(int nr) { cpu_start(nr); work(); }
void main(void)
{
    outb(0x21, 0xff); outb(0xa1, 0xff); outb(0x3f9, 0); outb(0x3fb, 0x80); outb(0x3f8, 1); outb(0x3f9, 0); outb(0x3fb, 3);
    static const u8 nr[26] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,128,47,240,241,255 };
    for (int i = 0; i < 26; i++) { u64 a = ((u64 *)vectors)[i]; int v = nr[i]; idt[v].lo = a; idt[v].sel = 8; idt[v].type = v == 128 ? 0xee : 0x8e; idt[v].mid = a >> 16; idt[v].hi = a >> 32; }
    u32 *mi = P2V(mbinfo); const char *cmd = mi[0] & 4 ? P2V(mi[4]) : 0; seed0 = arg(cmd, 's', 1); int want = arg(cmd, 'c', 1); steps = arg(cmd, 'n', 100) * 1000; longest = arg(cmd, 't', 100); what = arg(cmd, 'w', 127); npages = (code_end - code_start) / PG; cpu_start(0);
    pdpt[1] = page() | 7; str("\nWINDOWS INTERRUPT TEST: "); dec(fcount); str(" functions, "); dec(npages); str(" pages\n");
    if (want > 1) {
        for (u64 i = 0; i < (u64)(tramp_end - tramp); i++) ((u8 *)P2V(0x8000))[i] = tramp[i]; APIC(0x300) = 0xc4500; for (volatile int i = 0; i < 3000000; i++); APIC(0x300) = 0xc4608; for (volatile int i = 0; i < 300000; i++); APIC(0x300) = 0xc4608;
        u64 t = tsc(); while (up < (u32)want && tsc() - t < 60000000000ul) pause(); if (up < (u32)want) { str("only "); dec(up); str(" CPUs\nWINDOWS INTERRUPT TEST FAIL\n"); for (;;) outb(0xf4, 1); }
    }
    ncpu = want; dec(ncpu); str(" CPUs\n"); go = 1; work();
}
