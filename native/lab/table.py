"""Medians of the speed lab, and each variant against the first one in the same round."""
import collections, statistics as st, sys
D = collections.defaultdict(lambda: collections.defaultdict(dict)); names = []
for l in open(sys.argv[1]):
    f = l.split(); n, r = f[0], f[1]
    if n not in names: names.append(n)
    i = 2
    while i + 1 < len(f) and f[i] != "sizes":
        try: D[f[i]][n][r] = float(f[i + 1])
        except ValueError: pass
        i += 2
print("| | " + " | ".join(names) + " |"); print("|---" * (len(names) + 1) + "|")
for k in D:
    base = D[k][names[0]]; row = []
    for n in names:
        v = D[k][n]
        if not v: row.append("-"); continue
        m = st.median(v.values()); q = [100 * (v[r] / base[r] - 1) for r in v if r in base]
        row.append("%.2f" % m + ("" if n == names[0] or not q else " (%+.1f %%)" % st.median(q)))
    print("| %s | %s |" % (k, " | ".join(row)))
