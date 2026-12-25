#!/usr/bin/env python3
"""prof_report.py <profile> <engine dll> [folder with marks.txt, kallsyms, maps-*] : tables of what the virtual CPUs work on.

The profile comes from an engine with native/enginetest/prof.py (UWP_PROF=<file>)."""
import bisect, collections, glob, os, re, struct, sys

REC = struct.Struct("<IBBBBQQIIII16s")
IN = ["main loop", "programs", "Linux", "new code", "page tables", "devices", "waits", "idle"]
CODE, ENGINE, OTHER, BLOCK, WRITE, MODULE, START, STEPS, GONE = range(1, 10)


def symbols(path):
    """the function names of a DLL made by gcc (COFF symbol table)"""
    d = open(path, "rb").read()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec, _, symoff, nsym, optsize = struct.unpack_from("<HIIIH", d, pe + 6)
    if not symoff:
        return [], []
    secs = [struct.unpack_from("<I", d, pe + 24 + optsize + 40 * i + 12)[0] for i in range(nsec)]
    strs = symoff + 18 * nsym
    out, i = [], 0
    while i < nsym:
        o = symoff + 18 * i
        val, sec, typ, cls, aux = struct.unpack_from("<IhHBB", d, o + 8)
        if 0 < sec <= nsec and cls in (2, 3) and (typ == 0x20 or cls == 2 or typ):
            if d[o:o + 4] == b"\0\0\0\0":
                p = strs + struct.unpack_from("<I", d, o + 4)[0]
                n = d[p:d.index(b"\0", p)]
            else:
                n = d[o:o + 8].rstrip(b"\0")
            if not n.startswith(b"."):
                out.append((secs[sec - 1] + val, n.decode("latin1")))
        i += 1 + aux
    out.sort()
    return [a for a, _ in out], [n for _, n in out]


def main():
    prof, dll = sys.argv[1], sys.argv[2]
    extra = sys.argv[3] if len(sys.argv) > 3 else None
    sa, sn = symbols(dll)
    print("PROF %d function names" % len(sa))

    def fn(a):
        i = bisect.bisect_right(sa, a) - 1
        return sn[i] if i >= 0 and a - sa[i] < 1 << 20 else "%#x" % a

    ka, kn, maps, marks = [], [], collections.defaultdict(dict), []
    if extra:
        try:
            k = sorted((int(l.split()[0], 16), l.split()[2]) for l in open(os.path.join(extra, "kallsyms"), errors="replace") if len(l.split()) > 2)
            ka, kn = [a for a, _ in k], [n for _, n in k]
        except OSError:
            pass
        for f in glob.glob(os.path.join(extra, "maps-*")):
            names = []
            for l in open(f, errors="replace"):
                if l.startswith("# "):
                    names = l[2:].strip().strip(",").split(",")
                m = re.match(r"([0-9a-f]+)-([0-9a-f]+) (....) ([0-9a-f]+) \S+ \d+\s*(.*)", l)
                if m and "x" in m[3]:
                    e = (int(m[2], 16), int(m[4], 16), os.path.basename(m[5]) or "JIT")
                    maps[""][int(m[1], 16)] = e
                    for n in names:
                        maps[n][int(m[1], 16)] = e
        try:
            marks = [(float(l.split(None, 1)[0]), l.split(None, 1)[1].strip().replace("_", " ")) for l in open(os.path.join(extra, "marks.txt"))]
        except OSError:
            pass
    ma = {k: sorted(v) for k, v in maps.items()}

    def user(a, name=""):
        for k in (name, ""):
            v = ma.get(k)
            if v:
                i = bisect.bisect_right(v, a) - 1
                if i >= 0 and a < maps[k][v[i]][0]:
                    e, o, n = maps[k][v[i]]
                    return n, a - v[i] + o
        return "?", a

    def kern(a):
        i = bisect.bisect_right(ka, a) - 1
        return kn[i] if i >= 0 else "%#x" % a

    d = open(prof, "rb").read()
    recs = [REC.unpack_from(d, i) for i in range(0, len(d) - REC.size + 1, REC.size)]
    mods, t0, steps, times = {}, 0, collections.Counter(), []
    for r in recs:
        if r[3] == MODULE:
            mods[r[10]] = r[11].split(b"\0")[0].decode("latin1")
        elif r[3] == START:
            t0 = r[5] / 1e6
        elif r[3] == STEPS:
            steps[r[0] // 1000] += r[10]
    ph = [(max(0, (t - t0) * 1000), n) for t, n in marks] or [(0, "all")]
    if ph[0][0] > 1000:
        ph.insert(0, (0, "before"))
    ends = [p[0] for p in ph[1:]] + [1e18]

    # why was a block made?  Followed from the start
    why, alive, last, copies = {}, {}, {}, collections.Counter()
    reasons = {2: "after a write to it", 3: "had been thrown away to make room", 4: "a better one"}
    for r in recs:
        if r[3] == GONE:
            k = (r[6], r[7], r[10])
            if alive.pop(k, None):
                copies[r[7]] -= 1
                last[r[7]] = (r[2], last.get(r[7], (0, 0, 0))[1], r[6])
        elif r[3] == BLOCK:
            key, k = r[7], (r[6], r[7], r[10])
            y, dist = "new", None
            if key in last:
                g, kb, phys = last[key]
                if k in alive:
                    y = "it is there already"
                elif copies[key] > 0:
                    y = "the same code is there at another place"
                else:
                    y = reasons.get(g, "?") + ("" if phys == r[6] else ", now at another place")
                    if g == 3:
                        dist = ((r[8] - kb) & 0xffffffff) / 1024.0
            if k not in alive:
                copies[key] += 1
            alive[k] = 1
            last[key] = (0, r[8], r[6])
            why[id(r)] = (y, dist)

    for (a, name), b in zip(ph, ends):
        if name.startswith("-"):
            continue
        st = sum(n for s, n in steps.items() if a <= s * 1000 < b)
        rs = [r for r in recs if a <= r[0] < b]
        look = [r for r in rs if r[3] in (CODE, ENGINE, OTHER)]
        if st < 200 or not look:
            continue
        print("\nPROF ===== %s: %.0f s, looked %d times; 100%% is one CPU" % (name, (min(b, recs[-1][0]) - a) / 1000, st))
        pc = lambda n: 100.0 * n / st
        nm = lambda r: r[11].split(b"\0")[0].decode("latin1") or "?"

        def cat(r):
            return "Linux" if r[2] == 1 and r[4] == 0 else IN[r[2]] if r[2] < 8 else "?"
        tab = collections.defaultdict(collections.Counter)
        for r in look:
            tab[nm(r)][cat(r)] += 1
            tab["ALL"][cat(r)] += 1
        cols = ["programs", "Linux", "new code", "page tables", "devices", "waits", "main loop"]
        print("PROF %-18s %7s " % ("", "all") + " ".join("%11s" % c for c in cols))
        top = sorted(tab, key=lambda k: -sum(tab[k].values()))[:18]
        for k in top:
            print("PROF %-18s %6.1f%% " % (k, pc(sum(tab[k].values()))) + " ".join("%10.1f%%" % pc(tab[k][c]) for c in cols))

        def show(title, c, n, unit=None):
            print("PROF -- " + title)
            for k, v in c.most_common(n):
                print("PROF   %6.2f%% %s" % (pc(v), k))
        # the engine itself
        c = collections.Counter()
        for r in look:
            if r[3] == ENGINE:
                c["%s [%s]" % (fn(r[5]), cat(r))] += 1
            elif r[3] == OTHER:
                c["%s <- %s [%s]" % (mods.get(r[10], "?"), " <- ".join(fn(x) for x in r[7:10] if x), cat(r))] += 1
        show("work of the engine outside of the code made for the guest", c, 45)
        # with the callers, for the main loop
        c = collections.Counter()
        for r in look:
            if r[3] in (ENGINE, OTHER) and cat(r) == "main loop":
                c["%s <- %s" % (fn(r[5]) if r[3] == ENGINE else mods.get(r[10], "?"), " <- ".join(fn(x) for x in r[7:10] if x))] += 1
        show("main loop, with callers", c, 25)
        c = collections.Counter()
        for r in look:
            if r[3] in (ENGINE, OTHER) and r[2] == 1:
                g = kern(r[6]) if r[4] == 0 else "%s: %s" % (nm(r), user(r[6], nm(r))[0])
                c["%s for %s" % (fn(r[5]) if r[3] == ENGINE else mods.get(r[10], "?"), g)] += 1
        show("helpers of the engine, and which part of the guest calls them", c, 30)
        # the guest
        c, k = collections.Counter(), collections.Counter()
        for r in look:
            g = r[5] if r[3] == CODE else r[6]
            if r[2] == 1 and r[4] == 3:
                c["%s: %s" % (nm(r), user(g, nm(r))[0])] += 1
            elif r[2] == 1 and r[4] == 0:
                k[kern(g)] += 1
        show("programs of the guest and their libraries (with the helpers they call)", c, 30)
        show("functions of Linux (with the helpers they call)", k, 45)
        c = collections.Counter()
        for r in look:
            if r[3] == CODE and r[4] == 3:
                m, o = user(r[5], nm(r))
                if m != "JIT":
                    c["%s+%#x (%s)" % (m, o & ~63, nm(r))] += 1
        show("hottest places in programs", c, 20)
        # new blocks: 1 of 8 is in the file
        bl = [r for r in rs if r[3] == BLOCK]
        sec = (min(b, recs[-1][0]) - a) / 1000.0
        print("PROF -- new blocks: %.0f per second, %.1f MB per second (%.0f%% from the file)" % (8 * len(bl) / sec, 8 * sum(r[9] & 0xffff for r in bl) / 1e6 / sec, 100.0 * sum(r[2] == 1 for r in bl) / max(1, len(bl))))
        c, w, h = collections.Counter(), collections.Counter(), collections.Counter()
        for r in bl:
            y, dist = why[id(r)]
            c["%s: %s, %s%s" % (nm(r), "Linux" if r[4] == 0 else user(r[5], nm(r))[0], y, ", from the file" if r[2] else "")] += 1
            w[y] += 1
            if dist is not None:
                h[next(x for x in (256, 512, 640, 768, 896, 1024, 1280, 1536, 2048, 3072, 1 << 30) if dist < x)] += 1
        for k, v in w.most_common():
            print("PROF   %7.0f/s in all: %s" % (8 * v / sec, k))
        n = 0
        for k in sorted(h):
            n += h[k]
            print("PROF   %7.0f/s would still be there with %s MB" % (8 * n / sec, k if k < 1 << 30 else "endless"))
        for k, v in c.most_common(40):
            print("PROF   %7.0f/s %s" % (8 * v / sec, k))
        wr = [r for r in rs if r[3] == WRITE]
        c = collections.Counter()
        g = collections.Counter()
        for r in wr:
            who = "%s: %s" % (nm(r), "disk, network, ..." if r[4] == 9 else kern(r[5]) if r[4] == 0 else user(r[5], nm(r))[0])
            c[who] += 1 if r[10] else 16
            g[who] += r[10]
        print("PROF -- writes to pages with code: %.0f per second" % (sum(c.values()) / sec))
        for k, v in c.most_common(20):
            print("PROF   %7.0f/s, %7.0f blocks/s gone: %s" % (v / sec, g[k] / sec, k))


main()
