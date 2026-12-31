# In the installed Mint: how long does one read take, and what helps a program that is started with nothing in memory?  (after a big game)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
ms() { date +%s%3N; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate; pkill -f updatedb
cat > lat.py <<'P'
import os, mmap, time, random, sys
def run(bs, n, rnd, path):
    size = os.stat(path).st_size; fd = os.open(path, os.O_RDONLY | os.O_DIRECT); b = mmap.mmap(-1, bs); random.seed(bs); pos = 0; t = time.perf_counter()
    for i in range(n):
        if rnd: pos = random.randrange(size // bs) * bs
        elif pos + bs > size: pos = 0
        os.preadv(fd, [b], pos); pos += bs
    d = time.perf_counter() - t; os.close(fd)
    print("%5d KB %s: %.3f ms each, %.0f MB/s" % (bs >> 10, "anywhere " if rnd else "in a row ", d / n * 1000, bs * n / d / 1e6))
f = sys.argv[1]
for bs, n in ((4096, 3000), (32768, 2000), (131072, 1500), (524288, 600), (1048576, 400)): run(bs, n, True, f); run(bs, n, False, f)
P
sudo -n sh -c 'cd /; tar cf - usr/lib usr/share 2>/dev/null | head -c 1000000000 > /home/big.bin; sync'
{ ls -l /home/big.bin; cat /sys/block/vda/queue/read_ahead_kb /sys/block/vda/queue/scheduler /sys/block/vda/queue/nr_requests /sys/block/vda/queue/optimal_io_size; sudo -n python3 lat.py /home/big.bin; uname -r; cat /sys/kernel/mm/lru_gen/enabled /sys/kernel/mm/lru_gen/min_ttl_ms /sys/module/zswap/parameters/*; cat /sys/kernel/mm/transparent_hugepage/enabled; } > r.txt 2>&1; post r.txt reads
mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("browser.sessionstore.resume_from_crash", false); user_pref("media.autoplay.default", 0);' > ~/ffp/user.js
xprop -spy -root _NET_CLIENT_LIST 2>/dev/null | while read -r l; do echo "$(ms) $(echo "$l" | tr -cd ',' | wc -c)"; done > wins.txt &
sleep 2
io() { awk '{print $1, $3, $4}' /sys/block/vda/stat; }
one() { # name, program to end, command: ms until there is one window more, and what was read for it
  n=$1; e=$2; shift 2; a=$(tail -1 wins.txt | cut -d' ' -f2); d0=$(io); t=$(ms); ("$@" > /dev/null 2>&1 &); k=0
  while [ $k -lt 600 ]; do b=$(tail -1 wins.txt | cut -d' ' -f2); [ "$b" -gt "$a" ] && break; sleep 0.1; k=$((k+1)); done
  w=$(awk -v t=$t -v a=$a '$1 >= t && $2 > a {print $1; exit}' wins.txt); sleep 2; echo "$n $(( ${w:-$(ms)} - t )) ms: $(echo "$d0 $(io)" | awk '{printf "%d reads, %d MB, %d ms of them", $4-$1, ($5-$2)/2048, $6-$3}')"; case $e in thunar) thunar -q;; firefox) pkill -x firefox-bin; pkill -x firefox;; *) pkill -f $e;; esac; k=0; while [ "$(tail -1 wins.txt | cut -d' ' -f2)" -gt "$a" ] && [ $k -lt 50 ]; do sleep 0.1; k=$((k+1)); done; sleep 1; }
drop() { sudo -n sh -c 'sync; echo 3 > /proc/sys/vm/drop_caches'; sleep 1; }
round() { { echo "== $1"; [ "$2" = cold ] && drop; one files thunar thunar /usr; [ "$2" = cold ] && drop; one editor xed xed; [ "$2" = cold ] && drop; one calculator gnome-calculator gnome-calculator; [ "$2" = cold ] && drop; one firefox firefox firefox --profile $HOME/ffp $H/like.html#av1_480p.mp4,9; free -m | sed -n 2p; } > r.txt 2>&1; post r.txt "$1"; }
round warmup; round warm
for ra in 128 512 128 1024 2048 4096; do sudo -n sh -c "echo $ra > /sys/block/vda/queue/read_ahead_kb"; round "cold, $ra KB ahead" cold; done
sudo -n sync; sudo -n poweroff
