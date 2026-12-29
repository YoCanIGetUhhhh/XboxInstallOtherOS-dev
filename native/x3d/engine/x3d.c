/*
 * Windows programs in Linux that draw straight with the graphics card of the console: the part inside the engine.
 *
 * A library inside Linux (native/x3d/d3d9.cpp) writes its commands into its own memory and executes the instruction CPUID with a
 * number of our own.  Here the commands are copied out of the memory of Linux and given to x3d.dll, which draws in the thread of
 * the graphics card.  No driver in Linux is needed for that.  See x3d-proto.h.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "qemu/timer.h"
#include "qemu/main-loop.h"
#include "qemu/error-report.h"
#include "system/reset.h"
#include "system/uwp-memory.h"
#include "cpu.h"
#include "exec/exec-all.h"
#include "exec/cpu_ldst.h"
#include "tcg/helper-tcg.h"
#include "x3d-proto.h"
#include "x3d-host.h"

void gpu_thread_x3d(int ms);                       /* hw/display/virtio-gpu.c */
void uwp_files_own_next(void);                      /* native/uwp_files.c */

/* In native/uwp_x3d.c */
const struct X3DHost *uwp_x3d_host(void);

void x3d_call(CPUX86State *env, uintptr_t ra);     /* from helper_cpuid() */

typedef struct Piece {
    char *at;
    uint32_t size;
} Piece;

/* A page of Linux that is not there yet ends the instruction in the middle (Linux gets the page and starts the instruction again).
   So first all pages are looked up, and only then something happens.  The list stays for the next time. */
static __thread Piece *pieces;
static __thread unsigned pieces_max;

typedef struct Look {
    CPUX86State *env;
    uintptr_t ra;
    int mmu;
    unsigned n;
} Look;

static bool look(Look *l, vaddr at, size_t size, MMUAccessType how)
{
    while (size) {
        size_t part = MIN(size, -(at | TARGET_PAGE_MASK));
        char *p;

        if (l->n == pieces_max) {
            pieces_max = pieces_max ? pieces_max * 2 : 512;
            pieces = g_renew(Piece, pieces, pieces_max);
        }
        p = probe_access(l->env, at, part, how, l->mmu, l->ra);
        if (!p) {
            return false;
        }
        if (l->n && pieces[l->n - 1].at + pieces[l->n - 1].size == p && pieces[l->n - 1].size < (1u << 30)) {
            pieces[l->n - 1].size += part;
        } else {
            pieces[l->n].at = p;
            pieces[l->n++].size = part;
        }
        at += part;
        size -= part;
    }
    return true;
}

/* The lines of a picture (or one long line) */
static bool look_lines(Look *l, const X3DCall *c, MMUAccessType how)
{
    for (uint32_t z = 0; z < c->slices; z++) {
        for (uint32_t y = 0; y < c->rows; y++) {
            if (!look(l, c->data + (uint64_t)z * c->slice_pitch + (uint64_t)y * c->pitch, c->row, how)) {
                return false;
            }
        }
    }
    return true;
}

static void reset_all(void *opaque)
{
    const struct X3DHost *h = uwp_x3d_host();

    if (h) {
        h->forget(0);
    }
}

/* How far behind the app is.  When memory is short, the program waits until all of its pieces are done. */
static void waiting(const struct X3DHost *h, X3DCall *c)
{
    h->waiting(c->device, &c->result[0], &c->result[1]);
    if (c->result[1] && uwp_memory_left() < 160) {
        c->result[1] = MAX(c->result[1], X3D_MANY);
    }
}

void x3d_call(CPUX86State *env, uintptr_t ra)
{
    static bool begun;
    const struct X3DHost *h = uwp_x3d_host();
    Look l = { .env = env, .ra = ra, .mmu = cpu_mmu_index(env_cpu(env), false) };
    vaddr where = env->regs[R_EDX];
    uint32_t what = env->regs[R_ECX];
    X3DCall c;
    Piece own[2] = { };
    char *to = (char *)&c;
    uint64_t size;

    if (!(env->hflags & HF_CS64_MASK)) {
        where = (uint32_t)where;
    }
    if (what == X3D_OWN) {
        uwp_files_own_next();
        return;
    }
    /* Its own structure: also written to, so no surprise is possible later */
    if (!look(&l, where, sizeof(c), MMU_DATA_STORE) || l.n > 2) {
        return;
    }
    for (unsigned i = 0; i < l.n; i++) {
        own[i] = pieces[i];
        memcpy(to, own[i].at, own[i].size);
        to += own[i].size;
    }
    l.n = 0;
    memset(c.result, 0, sizeof(c.result));
    if (what == X3D_NOTE) {
        /* works without the drawing part, too */
    } else if (!h) {
        what = X3D_NOTHING;
    } else if (what != X3D_HELLO && what != X3D_FILE) {
        h->alive(c.device, qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL));
    }

    switch (what) {
    case X3D_HELLO:
        c.result[0] = X3D_ANSWER;
        c.result[1] = X3D_VERSION;
        if (c.id) {             /* it only wants to know whether somebody is here */
            break;
        }
        c.result[2] = h->new_device();
        h->alive(c.result[2], qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL));
        if (!begun) {
            begun = true;
            bql_lock();
            qemu_register_reset(reset_all, NULL);
            bql_unlock();
        }
        break;

    case X3D_FILE: {
        uint32_t all = 0, part;
        const char *f = h->file(c.id, &all);

        c.result[0] = f ? all : 0;
        if (!f || !c.data || c.row >= all) {
            break;
        }
        part = MIN(c.rows, all - c.row);
        if (!look(&l, c.data, part, MMU_DATA_STORE)) {
            break;
        }
        f += c.row;
        for (unsigned i = 0; i < l.n; i++) {
            memcpy(pieces[i].at, f, pieces[i].size);
            f += pieces[i].size;
        }
        c.result[1] = part;
        break;
    }

    case X3D_SUBMIT: {
        X3DBlock *b;
        unsigned i, first;
        char *o;

        size = c.data ? (uint64_t)c.row * c.rows * c.slices : 0;
        if (c.words > X3D_MOST_WORDS || size > X3D_MOST_DATA || (c.data && (c.rows > 65536 || c.slices > 65536)) ||
            !look(&l, c.stream, (size_t)c.words * 4, MMU_DATA_LOAD)) {
            break;
        }
        first = l.n;
        if (size) {
            /* a new piece begins here in any case */
            if (first == pieces_max) {
                pieces_max *= 2;
                pieces = g_renew(Piece, pieces, pieces_max);
            }
            pieces[l.n].at = NULL;
            pieces[l.n++].size = 0;
            if (!look_lines(&l, &c, MMU_DATA_LOAD)) {
                break;
            }
        }
        b = h->block(c.device, c.words, size);
        for (i = 0; !b && i < 100; i++) {
            /* No memory at all, for a moment: a texture without its picture would stay like that. */
            uwp_memory_reserve_use();
            uwp_memory_want(200 + (size >> 20));
            g_usleep(10 * 1000);
            b = h->block(c.device, c.words, size);
        }
        if (!b) {
            break;
        }
        for (i = 0, o = (char *)b->stream; i < first; i++) {
            memcpy(o, pieces[i].at, pieces[i].size);
            o += pieces[i].size;
        }
        for (o = (char *)b->data; i < l.n; i++) {
            if (pieces[i].size) {
                memcpy(o, pieces[i].at, pieces[i].size);
                o += pieces[i].size;
            }
        }
        h->push(b);
        waiting(h, &c);
        gpu_thread_x3d(0);
        break;
    }

    case X3D_READ: {
        uint32_t row, lines;
        const uint8_t *p = h->read(c.device, c.id, &row, &lines);

        if (!p) {
            break;
        }
        size = (uint64_t)c.row * c.rows * c.slices;
        if (row == c.row && lines >= c.rows * c.slices && size <= X3D_MOST_DATA) {
            if (!look_lines(&l, &c, MMU_DATA_STORE)) {
                break;
            }
            for (unsigned i = 0; i < l.n; i++) {
                memcpy(pieces[i].at, p, pieces[i].size);
                p += pieces[i].size;
            }
        }
        h->read_done(c.device, c.id);
        c.result[0] = 1;
        break;
    }

    case X3D_QUERY: {
        uint64_t v = 0;

        c.result[0] = h->query(c.device, c.id, &v);
        c.result[1] = v;
        c.result[2] = v >> 32;
        break;
    }

    case X3D_NOTE: {
        static int lines;
        char text[400];
        uint32_t n = MIN(c.row, sizeof(text) - 1);

        if (!n || !look(&l, c.data, n, MMU_DATA_LOAD)) {
            break;
        }
        to = text;
        for (unsigned i = 0; i < l.n; i++) {
            memcpy(to, pieces[i].at, pieces[i].size);
            to += pieces[i].size;
        }
        for (unsigned i = 0; i < n; i++) {
            if (text[i] < 32 || text[i] > 126) {
                text[i] = '?';
            }
        }
        text[n] = 0;
        if (qatomic_fetch_inc(&lines) < 400) {
            info_report("game: %s", text);
        }
        break;
    }

    case X3D_STATE:
        waiting(h, &c);
        break;
    }

    /* The answer */
    to = (char *)&c;
    for (unsigned i = 0; i < 2; i++) {
        memcpy(own[i].at, to, own[i].size);
        to += own[i].size;
    }
}
