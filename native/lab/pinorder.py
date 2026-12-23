"""pinorder.py cores|pairs|rest : numbers of the CPUs of this machine: one per core / both threads of the first core, then of
the next one / first one per core, then the second ones."""
import glob, sys
cores = []
for f in sorted(glob.glob("/sys/devices/system/cpu/cpu[0-9]*/topology/thread_siblings_list")):
    l = []
    for p in open(f).read().strip().split(","):
        a = p.split("-"); l += range(int(a[0]), int(a[-1]) + 1)
    if l not in cores: cores.append(l)
k = sys.argv[1]
if k == "cores": r = [c[0] for c in cores]
elif k == "pairs": r = [x for c in cores for x in c]
else: r = [c[0] for c in cores] + [x for c in cores for x in c[1:]]
print(",".join(map(str, r)))
