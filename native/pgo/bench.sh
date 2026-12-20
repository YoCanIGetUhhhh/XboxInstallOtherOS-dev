#!/bin/bash
# Speed comparison on the build machine: the same small Linux and CPU tests on the normal and the PGO engine,
# alternating (normal, PGO, normal, PGO, ...) so a busy moment on the machine hits both alike.
set -u
R=$(cygpath -m "$(pwd)")   # Windows-style path (D:/...): QEMU and the runner are Windows programs
OUT="$R/bench-results.txt"
: > "$OUT"
BIOS="$R/normal/pc-bios"
run_one() {   # $1 = flavor, $2 = round
    local dll="$R/$1/qemu.dll" ser="$R/serial-$1-$2.txt"
    rm -f "$ser"
    ( cd tools && ./pgo_runner.exe "$dll" "$R/out-$1-$2.txt" qemu-system-x86_64 -L "$BIOS" -M pc,usb=off,hpet=off \
        -accel tcg,thread=multi,tb-size=512 -cpu max -smp 4 -m 1024 -nodefaults -display none -monitor none \
        -serial "file:$ser" -kernel vmlinuz -initrd initrd.gz -append "console=ttyS0 rdinit=/init quiet panic=-1" -no-reboot ) > "$R/runner-$1-$2.txt" 2>&1
    grep -a "^BENCH [a-z0-9]* [0-9.]*" "$ser" | sed "s/^BENCH /$1 $2 /" >> "$OUT" || echo "$1 $2 FAILED" >> "$OUT"
    tail -n 1 "$R/runner-$1-$2.txt"
}
for round in 1 2 3; do
    run_one normal $round
    run_one pgo $round
done
python - "$OUT" <<'PYEOF' | tee -a "$GITHUB_STEP_SUMMARY" "$OUT.summary"
import sys, collections, statistics
d = collections.defaultdict(lambda: collections.defaultdict(list))
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) == 4 and p[3].replace('.', '', 1).isdigit():
        d[p[2]][p[0]].append(float(p[3]))
print("## Speed comparison on the build machine (seconds, lower is better; median of 3 runs)\n")
print("| test | normal | PGO | PGO change |")
print("|---|---|---|---|")
tn = tp = 0
for t in d:
    if "normal" in d[t] and "pgo" in d[t]:
        n, g = statistics.median(d[t]["normal"]), statistics.median(d[t]["pgo"])
        if t != "boot": tn += n; tp += g
        print("| %s | %.2f | %.2f | %+.1f%% |" % (t, n, g, (g - n) / n * 100 if n else 0))
if tn:
    print("| **all tests** | **%.2f** | **%.2f** | **%+.1f%%** |" % (tn, tp, (tp - tn) / tn * 100))
PYEOF
cat "$OUT.summary" >> "$OUT"
