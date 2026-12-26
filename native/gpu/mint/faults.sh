# In the installed Mint: Linux gives memory in pieces of 4 KB, each with an interruption of the program.  What do larger pieces (64 KB) change?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; uname -r; ls /sys/kernel/mm/transparent_hugepage; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1; mkdir -p ~/ff; firefox --headless --profile ~/ff --screenshot /tmp/s.png $H/page.html > /dev/null 2>&1
T=/sys/kernel/mm/transparent_hugepage
set_() { for k in 16 32 64 128 256 512 1024; do [ -e $T/hugepages-${k}kB/enabled ] && echo never | sudo -n tee $T/hugepages-${k}kB/enabled > /dev/null; done; echo madvise | sudo -n tee $T/enabled > /dev/null
  case $1 in *64*) echo always | sudo -n tee $T/hugepages-64kB/enabled > /dev/null;; esac; case $1 in *32*) echo always | sudo -n tee $T/hugepages-32kB/enabled > /dev/null;; esac; case $1 in *256*) echo always | sudo -n tee $T/hugepages-256kB/enabled > /dev/null;; esac; case $1 in *big*) echo always | sudo -n tee $T/enabled > /dev/null;; esac; }
sec() { a=$(date +%s%N); "$@" > /dev/null 2>&1; b=$(date +%s%N); echo $(( (b - a) / 1000000 )); }
cat > touch.py <<'X'
import mmap, time
n = 200 << 20
for k in range(3):
    m = mmap.mmap(-1, n); r = range(0, n, 4096); t = time.perf_counter()
    for i in r: m[i] = 1
    a = time.perf_counter()
    for i in r: m[i] = 2
    b = time.perf_counter(); m.close(); c = time.perf_counter()
    print("new memory %.2f us for each 4 KB, giving it back %.2f us" % ((2 * a - t - b) / len(r) * 1e6, (c - b) / len(r) * 1e6))
X
cat > forks.sh <<'X'
i=0; while [ $i -lt 300 ]; do /bin/true; i=$((i+1)); done
X
one() { set_ $1; { echo "$1 from $(up): $(cat $T/enabled), 64 KB: $(cat $T/hugepages-64kB/enabled)"; f=$(grep "^pgfault" /proc/vmstat); python3 touch.py; echo "300 programs in $(sec sh forks.sh) ms, python with GTK in $(sec python3 -c 'import gi; gi.require_version("Gtk","3.0"); from gi.repository import Gtk') ms, again $(sec python3 -c 'import gi; gi.require_version("Gtk","3.0"); from gi.repository import Gtk') ms"
  echo "Firefox: $(sec firefox --headless --profile $HOME/ff --screenshot /tmp/s.png $H/page.html) ms, $(sec firefox --headless --profile $HOME/ff --screenshot /tmp/s.png $H/page.html) ms, $(sec firefox --headless --profile $HOME/ff --screenshot /tmp/s.png $H/page.html) ms"
  rm -f o.txt; timeout 100 $P cmd /c "Z:\\tmp\\wrap32.exe 4 9 > Z:\\tmp\\o.txt" > g.txt 2> e.txt; k=0; while [ $k -lt 60 ] && ! grep -q "WRAP END" o.txt; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt | grep "^D3D9 "
  rm -f o.txt; timeout 100 $P cmd /c "Z:\\tmp\\scene932.exe 20 1400 300 100 > Z:\\tmp\\o.txt" > g.txt 2> e.txt; k=0; while [ $k -lt 60 ] && ! grep -q "END " o.txt; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt | tail -2
  echo "$f -> $(grep "^pgfault" /proc/vmstat); $(free -m | sed -n 2p)"; grep "thp_fault_alloc \|thp_fault_fallback \|thp_zero" /proc/vmstat | tr '\n' ' '; grep . $T/hugepages-64kB/stats/anon_fault_alloc $T/hugepages-64kB/stats/anon_fault_fallback | sed 's#.*/##' | tr '\n' ' '; echo "end $(up)"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$1"; }
one now; one 64; one 64-big; one 32; one 256; one now2; one 64-2
sudo -n sync; sudo -n poweroff
