"""proftable.py event names... : seconds of CPU time (or billions of events) for each function, side by side"""
import collections, re, sys
E = sys.argv[1]; N = sys.argv[2:]; D = {}
for n in N:
    c = D[n] = collections.Counter()
    for l in open("prof.%s.txt" % n, errors="replace"):
        m = re.match(r"\s*(\d+)\s+([0-9a-f]+)\s+(.*?)\s+\((.*)\)\s*$", l)
        if not m: continue
        p, ip, sym, dso = int(m[1]) / 1e9, int(m[2], 16), re.sub(r"\.(isra|part|constprop|cold|lto_priv)[.0-9]*", "", m[3].split("+")[0]), m[4]
        if ip >> 63 or "kernel" in dso or "kallsyms" in dso: k = "kernel: " + sym; g = "KERNEL"
        elif re.search(r"perf-\d+.map", dso) or "anon" in dso or "unknown" in dso or "JIT" in dso or dso.startswith("//"): k = g = "GENERATED CODE"
        elif "qemu" in dso or "bin/" in dso or dso.rstrip("/").split("/")[-1] == n: k = "emulator: " + sym; g = "EMULATOR"
        else: k = "library: " + dso.split("/")[-1] + " " + sym; g = "LIBRARIES"
        c[k] += p; c["ALL"] += p
        if k != g: c[g] += p
print("| %s | " % E + " | ".join(N) + " | difference |"); print("|---" * (len(N) + 2) + "|")
keys = sorted({k for n in N for k in D[n]}, key=lambda k: -max(D[n][k] for n in N))
show = keys[:45]
if len(N) > 1: show += [k for k in sorted(keys, key=lambda k: -abs(D[N[1]][k] - D[N[0]][k]))[:45] if k not in show]
for k in show: print("| %s | %s | %+.3f |" % (k[:60], " | ".join("%.3f" % D[n][k] for n in N), D[N[-1]][k] - D[N[0]][k]))
