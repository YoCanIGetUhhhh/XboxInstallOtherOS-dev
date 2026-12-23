"""proftable.py frequency names... : seconds of CPU time for each function, side by side"""
import collections, re, sys
F = float(sys.argv[1]); N = sys.argv[2:]; D = {}
for n in N:
    c = D[n] = collections.Counter()
    for l in open("prof.%s.txt" % n, errors="replace"):
        m = re.match(r"\s*([0-9a-f]+)\s+(.*?)\s+\((.*)\)\s*$", l)
        if not m: continue
        ip, sym, dso = int(m[1], 16), re.sub(r"\.(isra|part|constprop|cold|lto_priv)[.0-9]*", "", m[2].split("+")[0]), m[3]
        if ip >> 63 or "kernel" in dso or "kallsyms" in dso: k = "kernel: " + sym; g = "KERNEL"
        elif "qemu" in dso or "bin/" in dso or dso.rstrip("/").split("/")[-1] == n: k = "emulator: " + sym; g = "EMULATOR"
        elif "anon" in dso or "unknown" in dso or re.search(r"perf-\d+.map", dso) or "JIT" in dso or dso.startswith("//"): k = g = "GENERATED CODE"
        else: k = "library: " + dso.split("/")[-1] + " " + sym; g = "LIBRARIES"
        c[k] += 1 / F; c["ALL"] += 1 / F
        if k != g: c[g] += 1 / F
print("| seconds | " + " | ".join(N) + " |"); print("|---" * (len(N) + 1) + "|")
keys = sorted({k for n in N for k in D[n]}, key=lambda k: -max(D[n][k] for n in N))
for k in keys[:70]: print("| %s | %s |" % (k[:60], " | ".join("%.2f" % D[n][k] for n in N)))
