#!/usr/bin/env python3
"""chance.py <qemu-src> (after sweep.py): which part of the translated code is thrown away when space is needed.

Up to now it was the oldest one.  That is the worst choice for everything that comes again and needs a little more than there is
space for: when it is needed, it has just gone.  One start of the Steam client needs 850 MB of code, and the buffer has 768 MB:
each start made all of its blocks again, 56000 per second, and 896 MB would have been enough for nearly all of them.  Now it is
any of the older half, so most of it is still there the next time.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"
P = ROOT + "tcg/region.c"
s = open(P).read()
A = """/*
 * A region to be emptied: the one that was given out first, or -1.  The caller
 * takes its blocks out of all lists, waits until nobody uses them any more,
 * and calls tcg_region_free().
 */
int tcg_region_victim(void)
{
"""
assert s.count(A) == 1
i = s.index(A)
j = s.index("\n}\n", i) + 3
s = s[:i] + """/*
 * A region to be emptied: any of the older half, or -1.  The caller takes its
 * blocks out of all lists, waits until nobody uses them any more, and calls
 * tcg_region_free().
 *
 * If it were always the oldest one, a program that needs a little more space
 * than there is would find nothing any more when it does the same again.
 */
int tcg_region_victim(void)
{
    static uint32_t chance = 1;
    static int share = -1;
    int n = 0, k, r = -1;

    qemu_mutex_lock(&region.lock);
    if (share < 0) {
        /* For tests: this part of the regions in percent, 0: always the oldest */
        const char *e = getenv("UWP_EVICT");

        share = e && *e ? MIN(atoi(e), 100) : 50;
    }
    for (size_t i = 0; i < region.n; i++) {
        n += ((struct tcg_region_blocks *)(region_blocks + i * blocks_size))->state == REGION_FULL;
    }
    chance = chance * 1103515245 + 12345;
    k = n * share / 100;
    k = k > 1 ? (chance >> 16) % k : 0;
    /* The one with @k older ones */
    for (size_t i = 0; i < region.n && r < 0; i++) {
        struct tcg_region_blocks *b = region_blocks + i * blocks_size;
        int older = 0;

        if (b->state != REGION_FULL) {
            continue;
        }
        for (size_t j = 0; j < region.n; j++) {
            struct tcg_region_blocks *o = region_blocks + j * blocks_size;
            int32_t age = b->last_use - o->last_use;

            older += o->state == REGION_FULL && (age > 0 || (age == 0 && j < i));
        }
        if (older == k) {
            r = i;
            qatomic_set(&b->state, REGION_EVICT);
        }
    }
    qemu_mutex_unlock(&region.lock);
    return r;
}
""" + s[j:]
open(P, "w").write(s)
print("chance: tcg/region.c OK")
