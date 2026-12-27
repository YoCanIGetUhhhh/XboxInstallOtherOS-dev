# In the installed Mint: for what do the threads of a program wait that draws a lot with Direct3D 9 (WineD3D)?  50 looks per second at each thread.
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
cat > look.py <<'X'
import os, sys, time, collections
pid, secs = int(sys.argv[1]), float(sys.argv[2]); n = collections.Counter(); all_ = collections.Counter(); t0 = time.time(); cpu0 = {}
def stat(t):
    s = open("/proc/%d/task/%s/stat" % (pid, t)).read(); r = s[s.rindex(")") + 2:].split(); return r[0], int(r[11]), int(r[12])
while time.time() - t0 < secs:
    for t in os.listdir("/proc/%d/task" % pid):
        try:
            name = open("/proc/%d/task/%s/comm" % (pid, t)).read().strip(); st, u, k = stat(t); cpu0.setdefault(t, (name, u, k))
            if st == "R": what = "RUNS"
            else:
                s = [l.split()[1].split("+")[0] for l in open("/proc/%d/task/%s/stack" % (pid, t))]; s = [x for x in s if not x.startswith(("__schedule", "schedule", "do_syscall", "entry_", "__do_fast", "do_fast", "x64_sys", "__x64", "do_int80", "asm_", "ia32_sys"))]
                what = " < ".join(s[:5])
            n[(name, what)] += 1; all_[name] += 1
        except (OSError, ValueError): pass
    time.sleep(0.02)
el = time.time() - t0
for t, (name, u, k) in cpu0.items():
    try: _, a, b = stat(t)
    except OSError: continue
    if a + b - u - k > el: print("%s: %.0f%% in programs, %.0f%% in Linux" % (name, (a - u) / el, (b - k) / el))
for (name, what), c in n.most_common(60):
    if c * 100 >= 2 * all_[name] and all_[name] > 20: print("  %-16s %3.0f%%  %s" % (name, 100 * c / all_[name], what))
X
w() { n=$1; e=$2; s=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\$e $* > Z:\\tmp\\o.txt" > g.txt 2> e.txt & J=$!
  sleep 18; q=; for i in $(pgrep -f "$e"); do [ -n "$(cat /proc/$i/task/*/comm 2>/dev/null | grep wined3d_cs)" ] && q=$i; done; echo "process $q"; [ -n "$q" ] && sudo -n python3 look.py $q $s; wait $J; tr -d '\r' < o.txt | tail -${LINES_:-3}; echo "end $(up)"; pkill -9 -f "$e"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w scene scene932.exe 25 50 1400 300 100
w objects scene932.exe 25 50 1400 0 0
w dynamic scene932.exe 25 50 0 1400 0
w few scene932.exe 25 50 300 100 0
LINES_=9 w wrap wrap32.exe 40 9 9
sudo -n sync; sudo -n poweroff
