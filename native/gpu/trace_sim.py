#!/usr/bin/env python3
"""trace_sim.py <trace> [marks.txt] : how many blocks have to be made again with a code buffer of a certain size, and with other
rules for what is thrown away?  The trace comes from an engine with native/enginetest/trace.py and a buffer that never got full."""
import collections, struct, sys
import numpy as np

d = open(sys.argv[1], "rb").read()
t0 = struct.unpack_from("<q", d, 8)[0] / 1e6
BL = struct.Struct("<6IQQ16s")
o, blocks, slices = 16, [], []
while o + 12 <= len(d):
    k = struct.unpack_from("<I", d, o)[0]
    if k == 0x4B4C42:
        if o + BL.size > len(d):
            break
        blocks.append(BL.unpack_from(d, o)); o += BL.size
    elif k == 0x43494C53:
        ms, n = struct.unpack_from("<II", d, o + 4)
        slices.append((ms, np.frombuffer(d, "<u4", min(n, (len(d) - o - 12) // 4), o + 12))); o += 12 + 4 * n
    else:
        print("broken at", o); break
n = len(blocks)
size = np.array([b[3] for b in blocks], float)
ms = np.array([b[2] for b in blocks])
# the same block (place, code, flags) can have been made again after a write
ident = {}
who = np.zeros(n, int)
for i, b in enumerate(blocks):
    who[i] = ident.setdefault((b[6], b[4], b[5]), len(ident))
nid = len(ident)
isize = np.zeros(nid); isize[who] = size
content = {}
cid = np.zeros(nid, int)
for i, b in enumerate(blocks):
    cid[who[i]] = content.setdefault((b[4], b[5]), len(content))
print("TRACE %d blocks (1 of 8), %.0f MB in all; %d different ones, %.0f MB; %d with different code, %.0f MB; %d slices" % (
    n, size.sum() * 8 / 1e6, nid, isize.sum() * 8 / 1e6, len(content), 8e-6 * sum({c: isize[i] for i, c in enumerate(cid)}.values()), len(slices)))
marks = []
if len(sys.argv) > 2:
    try:
        marks = [((float(l.split(None, 1)[0]) - t0) * 1000, l.split(None, 1)[1].strip().replace("_", " ")) for l in open(sys.argv[2])]
    except OSError:
        pass
ph = marks or [(0, "all")]
if ph[0][0] > 1000:
    ph.insert(0, (0, "before"))
names = [p[1] for p in ph]
starts = np.array([p[0] for p in ph])
pof = [max(0, int(np.searchsorted(starts, s[0] - 250, "right")) - 1) for s in slices]
use = []
j = 0
for ms1, ids in slices:
    use.append(np.unique(who[ids]) if len(ids) else np.zeros(0, int))
first = np.full(nid, -1)
ws = collections.defaultdict(lambda: np.zeros(nid, bool))
for s, u in enumerate(use):
    f = u[first[u] < 0]; first[f] = s
    ws[pof[s]][u] = True
print("TRACE what is needed at all:")
new = collections.Counter()
for s, u in enumerate(use):
    new[pof[s]] += int((first[u] == s).sum())
dur = collections.Counter()
last = 0
for s, (m, _) in enumerate(slices):
    dur[pof[s]] += (m - last) / 1000; last = m
for p in sorted(ws):
    w = ws[p]
    print("TRACE   %-16s %6.1f s: %8d blocks run, %4.0f MB; %8d of them for the first time" % (names[p], dur[p], w.sum() * 8, isize[w].sum() * 8 / 1e6, new[p] * 8))


def fifo(cap, share=0.0, ghost=True, second=False, lru=False, scale=None):
    """first in, first out.  share > 0: blocks that are new get only this part of the buffer (2Q); second: what has run since it
    was made or looked at is kept once more; lru: what has not run for the longest time goes first"""
    sz = isize if scale is None else scale
    cap = cap * 1e6 / 8
    inside = np.zeros(nid, bool); seen = np.zeros(nid, bool); used = np.full(nid, -1)
    q = [collections.deque(), collections.deque()]; full = [0.0, 0.0]; lim = [cap, 0]
    if share:
        lim = [cap * share, cap * (1 - share)]
    miss = collections.Counter(); copied = collections.Counter()
    made = np.full(nid, -1)
    for s, u in enumerate(use):
        used[u] = s
        m = u[~inside[u]]
        miss[pof[s]] += len(m)
        for b in m:
            k = 1 if share and seen[b] else 0
            q[k].append(b); full[k] += sz[b]; inside[b] = True; seen[b] = True; made[b] = s
        for k in (0, 1):
            if share:       # what one part does not need the other one may use
                over = full[0] + full[1] - cap
                if over <= 0: continue
                k = 0 if full[0] > lim[0] else 1
            tries = 0
            while (full[0] + full[1] > cap) if share else full[k] > lim[k] > 0:
                if share: k = 0 if full[0] > lim[0] and q[0] else 1 if q[1] else 0
                if lru:
                    # sort the queue by the last use now and then
                    a = np.fromiter(q[k], int); a = a[np.argsort(used[a], kind="stable")]; q[k] = collections.deque(a[int(len(a) * .03):])
                    for b in a[:int(len(a) * .03)]:
                        inside[b] = False; full[k] -= sz[b]
                    continue
                b = q[k].popleft()
                if second and used[b] > made[b] and tries < len(q[k]):
                    made[b] = s; q[k].append(b); tries += 1; copied[pof[s]] += 1
                    continue
                inside[b] = False; full[k] -= sz[b]
            if share: break
    return miss, copied


def show(title, r):
    miss, copied = r
    row = " ".join("%7d" % (8 * (miss[p] - new[p])) for p in phases)
    print("TRACE %-34s %8d %s%s" % (title, 8 * sum(miss[p] - new[p] for p in phases), row, "   copied %d" % (8 * sum(copied.values())) if copied else ""))


phases = [p for p in sorted(ws) if not names[p].startswith("-")]
print("TRACE blocks that have to be made AGAIN, for each phase")
print("TRACE %-34s %8s %s" % ("", "all", " ".join("%7s" % names[p].replace("first", "1").replace("second", "2").replace("wine start", "w")[:7] for p in phases)))
small = np.maximum(isize - 60, 60)
import os
N = float(os.environ.get("TRACE_MB", "490"))        # 512 MB hold about 490 MB of blocks
for cap in (N * .8, N, N * 1.25, N * 1.5, N * 2):
    show("%4d MB, first in first out" % cap, fifo(cap))
for cap in (N,):
    show("%4d MB, blocks 60 bytes smaller" % cap, fifo(cap, scale=small))
    show("%4d MB, longest not used" % cap, fifo(cap, lru=True))
    show("%4d MB, what has run is kept" % cap, fifo(cap, second=True))
    for sh in (.2, .35, .5):
        show("%4d MB, new ones get %d%%" % (cap, sh * 100), fifo(cap, share=sh))
    show("%4d MB, new 35%%, 60 bytes smaller" % cap, fifo(cap, share=.35, scale=small))
