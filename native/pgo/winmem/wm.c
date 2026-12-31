/* wm.c : a tiny system that uses addresses like the kernel of Windows: parts of its upper half belong to a session or to one process and are
   not global, the page tables can be seen in themselves, code in a session, large pages, no PCID.  Everything that is read, written and run
   is compared with what the page tables say. */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long u64;
#define BASE 0xffffffff80000000ul
#define P2V(p) ((void *)(BASE + (u64)(p)))
#define PG 4096ul
static inline void outb(u16 p, u8 v) { asm volatile("outb %0, %1" :: "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; asm volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void invlpg(u64 a) { asm volatile("invlpg (%0)" :: "r"(a) : "memory"); }
static inline void lcr3(u64 a) { asm volatile("movq %0, %%cr3" :: "r"(a) : "memory"); }
static inline u64 rcr2(void) { u64 v; asm volatile("movq %%cr2, %0" : "=r"(v)); return v; }
static void pge(void) { u64 c; asm volatile("movq %%cr4, %0; movq %0, %%rcx; andq $~0x80, %%rcx; movq %%rcx, %%cr4; movq %0, %%cr4" : "=&r"(c) :: "rcx", "memory"); }
static void put(char c) { if (c == '\n') put('\r'); while (!(inb(0x3fd) & 0x20)); outb(0x3f8, c); }
static void str(const char *s) { while (*s) put(*s++); }
static void hex(u64 v) { char b[17]; int i = 16; b[16] = 0; do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); str(b + i); }
static void dec(u64 v) { char b[21]; int i = 20; b[20] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); str(b + i); }
typedef struct { u64 r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax, vec, err, rip, cs, fl, rsp, ss; } regs;
extern char vectors[], fix_read[], fix_write[], bad_read[], bad_write[], bad_exec[], user_code[], user_code_end[], int_top[], _end[]; extern u64 gdt[]; extern u8 tss[]; extern u64 pml4[], pdpt[];
int try_read(const void *va, u32 *v), try_write(void *va, u32 v), try_exec(const void *va, u32 *v), user(int op, const void *va, u32 *v); void user_leave(int r, u32 v);
static u64 exec_va, faults;
void trap(regs *r)
{
    if (r->cs & 3) { if (r->vec == 128) user_leave(0, r->rcx); if (r->vec == 14) { faults++; user_leave(1, r->rcx); } }
    if (r->vec == 14) {
        faults++;
        if (r->rip == (u64)fix_read) { r->rip = (u64)bad_read; return; } if (r->rip == (u64)fix_write) { r->rip = (u64)bad_write; return; }
        if (r->rip == exec_va) { r->rip = (u64)bad_exec; r->rsp += 8; return; }
    }
    str("TRAP "); dec(r->vec); str(" at "); hex(r->rip); str(" error "); hex(r->err); str(" address "); hex(rcr2()); str(" sp "); hex(r->rsp); str("\nWINDOWS MEMORY TEST FAIL\n"); for (;;) outb(0xf4, 1);
}
static struct { u16 lo, sel; u8 ist, type; u16 mid; u32 hi, z; } idt[256];
static u64 seed = 88172645463325252ul; static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed >> 16; }
static u64 next = 32ul << 20; static u64 page(void) { u64 p = next; next += PG; for (u64 *q = P2V(p), i = 0; i < 512; i++) q[i] = 0; return p; }

#define SPACES 24
#define GROUPS 3
#define DATA 3000
enum { SES, HYP, GLO, USR, KINDS };
static const u64 VA[KINDS] = { 0xfffff90000000000ul, 0xfffff70000000000ul, 0xfffffa8000000000ul, 0x0000000010000000ul };
static const int PAGES[KINDS] = { 1024, 200, 512, 512 }; static const int OWNERS[KINDS] = { GROUPS, SPACES, 1, SPACES };
#define SELF 0x1edul
static u64 root[SPACES], *pt[KINDS][SPACES][2]; static u16 at[KINDS][SPACES][1024]; static u8 perm[KINDS][SPACES][1024];     /* which data page + 1; 1 writable, 2 runs */
static u64 dat[DATA]; static u32 id[DATA], scr[DATA], ids = 1; static int cur; static u64 wrong_n, done[16];
static u64 big[GROUPS]; static u32 bigid[GROUPS][2]; static u64 *bigpd[GROUPS];                  /* two large pages for each session */
static void content(int d) { u32 *q = P2V(dat[d]); u8 *c = (u8 *)q + 64; id[d] = ++ids * 2654435761u; q[0] = id[d]; c[0] = 0xb8; *(u32 *)(c + 1) = id[d]; c[5] = 0xc3; }
static u64 *table(u64 pdpt_, u64 va) { u64 *a = P2V(pdpt_), *b; int i = (va >> 30) & 511, j = (va >> 21) & 511; if (!a[i]) a[i] = page() | 7; b = P2V(a[i] & ~0xffful); if (!b[j]) b[j] = page() | 7; return P2V(b[j] & 0xffffffffff000ul); }
static int owner(int k, int s) { return k == SES ? s % GROUPS : k == GLO ? 0 : s; }
static u64 pte(int k, int d, int p) { return d ? dat[d - 1] | 1 | (p & 1 ? 2 : 0) | (p & 2 ? 0 : 1ul << 63) | (k == USR ? 4 : 0) | (k == GLO ? 0x100 : 0) : 0; }
static struct { u32 step, how, from, to, run, runv, sw, large, clean, code; } h[KINDS][SPACES][1024]; static u32 swat, lastpge, lastlarge, codeat[DATA];
static void wrong(const char *s, int k, int o, int n, u64 a, u64 b) { if (wrong_n++ < 12) { str("WRONG "); str(s); str(": kind "); dec(k); str(" owner "); dec(o); str(" page "); dec(n); str(" now space "); dec(cur); str(": "); hex(a); str(" instead of "); hex(b); str(", step "); dec(done[15]); str("\n   last change at "); dec(h[k][o][n].step); str(" how "); dec(h[k][o][n].how); str(" data page "); dec(h[k][o][n].from); str(" -> "); dec(h[k][o][n].to); str(" rights "); dec(perm[k][o][n]); str(", ran at "); dec(h[k][o][n].run); str(" with "); hex(h[k][o][n].runv); str(", this space since "); dec(swat); str(", all forgotten at "); dec(lastpge); str(", large page at "); dec(lastlarge); if (at[k][o][n]) { str(", its code from "); dec(codeat[at[k][o][n] - 1]); } for (int x = 0; x < OWNERS[k]; x++) for (int d = at[k][x][n]; d; d = 0) if (id[d - 1] == a) { str(", that is the code of owner "); dec(x); } str("\n"); } }
static int kind(int *o, int *n) { int k = rnd() & 3; *n = rnd() % (rnd() & 1 ? 40 : PAGES[k]); *o = owner(k, cur); return k; }
static void look(void)      /* one access to a page of the current space */
{
    int o, n, k = kind(&o, &n), d = at[k][o][n], p = perm[k][o][n], u = k == USR && (rnd() & 1), r; u64 va = VA[k] + n * PG; u32 v = 0;
    switch (rnd() % 8) {
    default: r = u ? user(0, (void *)va, &v) : try_read((void *)va, &v); if (r != !d) wrong("read, fault", k, o, n, r, !d); else if (d && v != id[d - 1]) wrong("read", k, o, n, v, id[d - 1]); done[0]++; break;
    case 1: case 2: v = rnd(); { u32 w = v; r = u ? user(1, (void *)(va + 8), &v) : try_write((void *)(va + 8), v); int no = !d || (u ? !(p & 1) : !(p & 1)); if (r != no) wrong("write, fault", k, o, n, r, no); else if (!no) { scr[d - 1] = w; if (((u32 *)P2V(dat[d - 1]))[2] != w) wrong("write", k, o, n, ((u32 *)P2V(dat[d - 1]))[2], w); u64 e = pt[k][o][n >> 9][n & 511]; if ((e & 0x60) != 0x60) wrong("accessed, dirty", k, o, n, e, 0x60); } } done[1]++; break;
    case 3: case 4: case 5: exec_va = va + 64; if (!u) { h[k][o][n].run = done[15]; } r = u ? user(2, (void *)exec_va, &v) : try_exec((void *)exec_va, &v); exec_va = 0; if (r != !(d && (p & 2))) wrong("run, fault", k, o, n, r, !(d && (p & 2))); else if (d && (p & 2) && v != id[d - 1]) wrong("run", k, o, n, v, id[d - 1]); if (!r) h[k][o][n].runv = v; done[2]++; break;
    }
}
static void change(void)    /* another page, or none, somewhere */
{
    int k = rnd() & 3, s = rnd() % SPACES, o, n = rnd() % (rnd() & 1 ? 40 : PAGES[k]); if (rnd() & 1) s = cur; o = owner(k, s); int here = o == owner(k, cur), was = at[k][o][n], d = rnd() % 5 ? 1 + rnd() % DATA : 0, p = rnd() & 3; if (rnd() % 4 == 0 && was) d = was;
    u64 va = VA[k] + n * PG, e = pte(k, d, p), *q = &pt[k][o][n >> 9][n & 511];
    if (here && (rnd() & 1)) *(volatile u64 *)(0xffff000000000000ul | SELF << 39 | ((va >> 9) & 0x7ffffffff8ul)) = e; else *(volatile u64 *)q = e;
    at[k][o][n] = d; perm[k][o][n] = p; if (*q != e) wrong("table", k, o, n, *q, e); h[k][o][n].step = done[15]; h[k][o][n].from = was; h[k][o][n].to = d; h[k][o][n].how = here ? 0 : 9; if (here && was) { if (k != GLO && rnd() % 8 == 0) { h[k][o][n].how = 1; lcr3(root[cur]); } else if (rnd() % 60 == 0) { h[k][o][n].how = 2; lastpge = done[15]; pge(); } else { h[k][o][n].how = 3; invlpg(va + (rnd() & 0xfff)); } } done[3]++;
}
static void clean(void)     /* takes the marks "accessed" and "dirty" away, like a system that writes pages to its disk */
{
    int o, n, k = kind(&o, &n); u64 *q = &pt[k][o][n >> 9][n & 511], va = VA[k] + n * PG, e; u32 v; if (!at[k][o][n]) return; asm volatile("lock andq %1, %0" : "+m"(*q) : "r"(~0x60ul)); if (k != GLO && (rnd() & 1)) lcr3(root[cur]); else invlpg(va);
    try_read((void *)va, &v); e = *q; if ((e & 0x60) != 0x20) wrong("after a read", k, o, n, e, 0x20); if (perm[k][o][n] & 1) { try_write((void *)(va + 8), 1); e = *q; if ((e & 0x60) != 0x60) wrong("after a write", k, o, n, e, 0x60); } done[4]++;
}
static void large(void)     /* the two large pages of the session: swap them, or look */
{
    int g = cur % GROUPS; u64 va = VA[SES] + (8ul << 21); u32 v; int w = rnd() & 1;
    if (rnd() % 6 == 0) { u64 t = bigpd[g][8]; bigpd[g][8] = bigpd[g][9]; bigpd[g][9] = t; u32 i = bigid[g][0]; bigid[g][0] = bigid[g][1]; bigid[g][1] = i; if (rnd() & 1) lcr3(root[cur]); else { invlpg(va + (rnd() & 0x1fffff)); invlpg(va + 0x200000 + (rnd() & 0x1fffff)); } }
    if (try_read((void *)(va + w * 0x200000 + (rnd() % 512) * PG), &v) || v != bigid[g][w]) wrong("large page", SES, g, w, v, bigid[g][w]); exec_va = va + w * 0x200000 + (rnd() % 512) * PG + 64; if (try_exec((void *)exec_va, &v) || v != bigid[g][w]) wrong("run in a large page", SES, g, w, v, bigid[g][w]); exec_va = 0; done[5]++;
}
void main(void)
{
    u64 steps = 6000000; outb(0x3f9, 0); outb(0x3fb, 0x80); outb(0x3f8, 1); outb(0x3f9, 0); outb(0x3fb, 3);
    u64 *g5 = &gdt[5], t = (u64)tss; g5[0] = 0x0000890000000067ul | (t & 0xffffff) << 16 | (t >> 24 & 0xff) << 56; g5[1] = t >> 32; asm volatile("ltr %w0" :: "r"(0x28)); *(u64 *)(tss + 4) = (u64)int_top;
    static const u8 nr[22] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,128 };
    for (int i = 0; i < 22; i++) { u64 a = ((u64 *)vectors)[i]; int v = nr[i]; idt[v].lo = a; idt[v].sel = 8; idt[v].type = v == 128 ? 0xee : 0x8e; idt[v].mid = a >> 16; idt[v].hi = a >> 32; }
    struct { u16 l; u64 b; } __attribute__((packed)) ip = { sizeof idt - 1, (u64)idt }; asm volatile("lidt %0" :: "m"(ip));
    extern u32 mbinfo; u32 *mi = P2V(mbinfo); if (mi[0] & 4) for (char *q = P2V(mi[4]); *q; q++) if (q[0] == 's' && q[1] == '=') { u64 v = 0; for (q += 2; *q >= '0' && *q <= '9'; q++) v = v * 10 + *q - '0'; seed ^= v * 0x9e3779b97f4a7c15ul; for (int i = 0; i < 20; i++) rnd(); break; }
    str("\nWINDOWS MEMORY TEST\n"); u64 up = page(); for (u64 *q = P2V(up), i = 0; i < 1024 / 2; i++) q[i] = 0;
    for (int d = 0; d < DATA; d++) { dat[d] = page(); content(d); }
    u64 us = page(); for (u64 i = 0; i < (u64)(user_code_end - user_code); i++) ((u8 *)P2V(us))[i] = user_code[i];
    u64 glo = page(), ses[GROUPS]; next = (next + 0x1fffff) & ~0x1ffffful;
    for (int g = 0; g < GROUPS; g++) { ses[g] = page(); }
    for (int s = 0; s < SPACES; s++) {
        root[s] = page(); u64 *r = P2V(root[s]), low = page(), hyp = page(); r[511] = pml4[511]; r[0] = low | 7; r[(VA[HYP] >> 39) & 511] = hyp | 3; r[(VA[SES] >> 39) & 511] = ses[s % GROUPS] | 3; r[(VA[GLO] >> 39) & 511] = glo | 3; r[SELF] = root[s] | 3 | 1ul << 63;
        pt[HYP][s][0] = table(hyp, VA[HYP]); pt[USR][s][0] = table(low, VA[USR]); table(low, 0x7fffe000)[(0x7fffe000 >> 12) & 511] = us | 7;
    }
    for (int g = 0; g < GROUPS; g++) { pt[SES][g][0] = table(ses[g], VA[SES]); pt[SES][g][1] = table(ses[g], VA[SES] + 0x200000); }
    pt[GLO][0][0] = table(glo, VA[GLO]); next = (next + 0x1fffff) & ~0x1ffffful;
    for (int g = 0; g < GROUPS; g++) { u64 *a = P2V(ses[g]); bigpd[g] = P2V(a[0] & ~0xffful); for (int w = 0; w < 2; w++) { u64 p = next; next += 0x200000; bigid[g][w] = ++ids * 2654435761u; for (int i = 0; i < 512; i++) { u32 *q = P2V(p + i * PG); u8 *c = (u8 *)q + 64; q[0] = bigid[g][w]; c[0] = 0xb8; *(u32 *)(c + 1) = bigid[g][w]; c[5] = 0xc3; } bigpd[g][8 + w] = p | 0x83; } }
    lcr3(root[0]); pge();
    for (u64 i = 1; i <= steps && wrong_n < 12; i++) {
        done[15] = i;
        switch (rnd() % 64) {
        case 0: case 1: case 2: cur = rnd() % (rnd() & 1 ? 5 : SPACES); swat = i; lcr3(root[cur]); done[6]++; break;
        case 3 ... 8: change(); break;
        case 9: for (int j = rnd() % 90; j; j--) change(); break;
        case 10: clean(); break; case 11: case 12: lastlarge = i; large(); break;
        case 13: { int d = rnd() % DATA; codeat[d] = i; content(d); done[7]++; break; }
        case 14: lcr3(root[cur]); break;
        default: look();
        }
        if (i % 1000000 == 0) { dec(i); str(" steps, "); dec(faults); str(" faults, "); dec(wrong_n); str(" wrong\n"); }
    }
    static const char *n[8] = { "reads ", ", writes ", ", runs ", ", changes ", ", cleaned ", ", large ", ", switches ", ", new code " }; for (int i = 0; i < 8; i++) { str(n[i]); dec(done[i]); }
    str(wrong_n ? "\nWINDOWS MEMORY TEST FAIL\n" : "\nWINDOWS MEMORY TEST PASS\n"); for (;;) { outb(0xf4, wrong_n != 0); asm volatile("cli; hlt"); }
}
