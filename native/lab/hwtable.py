"""hwtable.py hw.txt : median of each hardware counter for each variant, in millions, and the difference to the first variant."""
import collections, statistics, sys

v = collections.defaultdict(lambda: collections.defaultdict(list)); names = []; events = []
for l in open(sys.argv[1]):
    n, e, x = l.split()
    e = e.replace(":u", "")
    if n not in names: names.append(n)
    if e not in events: events.append(e)
    v[e][n].append(float(x) / 1e6)
if names:
    print("| counter (millions) | " + " | ".join(names) + " |"); print("|---" * (len(names) + 1) + "|")
    for e in events:
        m = [statistics.median(v[e][n]) for n in names]
        print("| %s | " % e + " | ".join("%.1f" % x + ("" if i == 0 else " (%+.1f %%)" % (100 * (x / m[0] - 1))) for i, x in enumerate(m)) + " |")
