// g: work like that of a game's main thread of 2006: a tree of objects with virtual functions, matrices, culling, lists, sorting, strings
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <strings.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void *volatile sink; static uint32_t seed = 12345; static uint32_t rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8; }
static float frnd(float a) { return (rnd() & 0xffff) / 65536.0f * a; }
struct Vec { float x, y, z; };
struct Mat { float m[3][3]; };
struct Xf { Mat r; Vec t; float s; };
static void mul(Mat *o, const Mat *a, const Mat *b) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) o->m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]; }
static __attribute__((noinline)) void combine(Xf *o, const Xf *p, const Xf *l)
{
    mul(&o->r, &p->r, &l->r); o->s = p->s * l->s;
    float x = l->t.x, y = l->t.y, z = l->t.z;
    o->t.x = p->t.x + p->s * (p->r.m[0][0] * x + p->r.m[0][1] * y + p->r.m[0][2] * z);
    o->t.y = p->t.y + p->s * (p->r.m[1][0] * x + p->r.m[1][1] * y + p->r.m[1][2] * z);
    o->t.z = p->t.z + p->s * (p->r.m[2][0] * x + p->r.m[2][1] * y + p->r.m[2][2] * z);
}
struct Plane { Vec n; float d; };
struct Culler { Plane p[6]; unsigned active; int seen, tests; };
struct Obj { int refs; Obj *parent; unsigned flags; Xf local, world; Vec bc; float br; char name[16]; char pad[60]; Obj() : refs(1), parent(0), flags(0) {} virtual ~Obj() {} virtual void update(float t) = 0; virtual void cull(Culler *c) = 0; virtual int type() const { return 0; } };
static __attribute__((noinline)) void bound(Obj *o, const Xf *w) { o->br = o->br > 0 ? o->br : 1; (void)w; }
struct Leaf : Obj {
    float verts[24];
    void update(float t) override { if (parent) combine(&world, &parent->world, &local); else world = local; bound(this, &world); flags |= 1; if (flags & 16) local.t.x += t * 0.001f; }
    void cull(Culler *c) override { unsigned a = c->active; for (int i = 0; i < 6; i++) if (c->active & 1u << i) { const Plane &p = c->p[i]; float d = p.n.x * world.t.x + p.n.y * world.t.y + p.n.z * world.t.z - p.d; c->tests++; if (d <= -br) { c->active = a; return; } if (d >= br) c->active &= ~(1u << i); } c->active = a; c->seen++; }
    int type() const override { return 1; }
};
struct Node : Obj {
    Obj **kids; unsigned n, cap;
    Node() : kids(0), n(0), cap(0) {}
    void add(Obj *o) { if (n == cap) { cap = cap ? cap * 2 : 4; kids = (Obj **)realloc(kids, cap * sizeof *kids); } kids[n++] = o; o->parent = this; }
    void update(float t) override { if (parent) combine(&world, &parent->world, &local); else world = local; for (unsigned i = 0; i < n; i++) if (kids[i]) kids[i]->update(t); }
    void cull(Culler *c) override { if (flags & 2) return; unsigned a = c->active; for (int i = 0; i < 6; i++) if (a & 1u << i) { const Plane &p = c->p[i]; float d = p.n.x * world.t.x + p.n.y * world.t.y + p.n.z * world.t.z - p.d; if (d <= -br * 100) return; } for (unsigned i = 0; i < n; i++) if (kids[i]) kids[i]->cull(c); c->active = a; }
    int type() const override { return 2; }
};
static Obj *make(int depth, int *count)
{
    Obj *o; if (depth == 0 || rnd() % 7 == 0) o = new Leaf; else { Node *n = new Node; int k = 3 + rnd() % 5; for (int i = 0; i < k; i++) { Obj *c = make(depth - 1, count); n->add(c); sink = malloc(rnd() % 6000 + 40); } o = n; }
    ++*count; memset(&o->local, 0, sizeof o->local); float a = frnd(6.28f); o->local.r.m[0][0] = cosf(a); o->local.r.m[0][1] = -sinf(a); o->local.r.m[1][0] = sinf(a); o->local.r.m[1][1] = cosf(a); o->local.r.m[2][2] = 1; o->local.s = 1; o->local.t.x = frnd(200) - 100; o->local.t.y = frnd(200) - 100; o->local.t.z = frnd(50); o->br = 1 + frnd(20); snprintf(o->name, sizeof o->name, "obj%u", rnd() % 100000); if (rnd() % 10 == 0) o->flags |= 16; return o;
}
struct Item { Item *next; unsigned id; float dist; char body[40]; };
static __attribute__((noinline)) Item *find(Item *l, unsigned id) { while (l && l->id != id) l = l->next; return l; }
static int cmp(const void *a, const void *b) { float x = (*(Item **)a)->dist, y = (*(Item **)b)->dist; return x < y ? -1 : x > y; }
struct Hash { Item *b[1021]; };
static __attribute__((noinline)) unsigned hash(const char *s) { unsigned h = 0; while (*s) { char c = *s++; if (c >= 'A' && c <= 'Z') c += 32; h = h * 33 + c; } return h; }
int main(void)
{
    bool first = getpid() == 1; if (first) { mount("proc", "/proc", "proc", 0, 0); mount("devtmpfs", "/dev", "devtmpfs", 0, 0); }
    int count = 0; Obj *root = make(getenv("DEPTH") ? atoi(getenv("DEPTH")) : 8, &count); Culler c; for (int i = 0; i < 6; i++) { float a = i * 1.047f; c.p[i].n.x = cosf(a); c.p[i].n.y = sinf(a); c.p[i].n.z = 0; c.p[i].d = -150; }
    static Hash h; const int items = 6000; Item **v = new Item *[items], **s = new Item *[items]; for (int i = 0; i < items; i++) { Item *t = new Item; t->id = i; t->dist = frnd(1000); snprintf(t->body, 40, "Data\\Meshes\\Thing%05d.NIF", i); unsigned k = hash(t->body) % 1021; t->next = h.b[k]; h.b[k] = t; v[i] = t; }
    printf("GAME %d bit, %d objects\n", (int)sizeof(void *) * 8, count); double sum = 0;
    struct { const char *name; int rounds; } part[] = { { "tree, matrices (x87)", 2 }, { "culling (x87, calls)", 3 }, { "lists and strings", 3 }, { "sorting", 2 } };
    for (int k = 0; k < 4; k++) {
        double best = 1e9; unsigned long check = 0;
        for (int r = 0; r < 4; r++) {
            double t = now(); for (int i = 0; i < part[k].rounds; i++) {
                if (k == 0) root->update(0.016f); else if (k == 1) { c.active = 63; c.seen = c.tests = 0; root->cull(&c); check += c.seen; }
                else if (k == 2) { for (int j = 0; j < items; j++) { const char *n = v[(j * 7919u) % items]->body; Item *x = find(h.b[hash(n) % 1021], v[(j * 7919u) % items]->id); check += x ? x->id : 0; if (x && !strcasecmp(x->body, n)) check++; } }
                else { for (int j = 0; j < items; j++) { s[j] = v[j]; v[j]->dist = (v[j]->dist * 16807.0f) - floorf(v[j]->dist * 16.807f) * 1000; } qsort(s, items, sizeof *s, cmp); check += s[0]->id; } }
            t = now() - t; if (t < best) best = t; }
        printf("GAME %-24s %8.2f ms (%lu)\n", part[k].name, best, check); fflush(stdout); sum += best;
    }
    printf("GAME all %.2f ms\nGAME end\n", sum); fflush(stdout); if (first) { sync(); reboot(RB_POWER_OFF); for (;;) pause(); } return 0;
}
#ifdef OWN_NEW
void *operator new(__SIZE_TYPE__ n) { return malloc(n); }
void *operator new[](__SIZE_TYPE__ n) { return malloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete(void *p, __SIZE_TYPE__) noexcept { free(p); }
extern "C" void __cxa_pure_virtual(void) { abort(); }
#endif
