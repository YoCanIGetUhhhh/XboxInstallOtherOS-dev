# In the installed Mint: a program draws a lot with Direct3D 9.  Who waits for whom in one picture: its thread, the one of WineD3D, the X server, the window manager?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; xrandr | grep "\*"; xfconf-query -c xfwm4 -l -v | grep -i "vblank\|compos\|unredir"; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
cat > tl.py <<'X'
import re, sys, collections
names = {0xb1: "DIRTYFB", 0x42: "EXECBUFFER", 0x48: "WAIT", 0x44: "CREATE", 0x46: "FROM_HOST", 0x47: "TO_HOST", 0x41: "MAP", 0x45: "INFO", 0xbc: "ATOMIC", 0xb0: "PAGE_FLIP", 0x3a: "VBLANK", 0x09: "GEM_CLOSE", 0x2e: "FD_TO_HANDLE", 0x2d: "HANDLE_TO_FD", 0xbb: "CURSOR2", 0xa3: "CURSOR"}
sysn = {"16": "ioctl", "7": "poll", "232": "epoll_wait", "281": "epoll_pwait", "20": "writev", "47": "recvmsg", "0": "read", "1": "write", "168": "poll", "54": "ioctl", "146": "writev", "372": "recvmsg", "371": "recvfrom", "240": "futex", "422": "futex", "158": "sched_yield", "77": "getrusage", "202": "futex", "228": "clock_gettime"}
ev = []; ent = {}; tot = collections.Counter(); cnt = collections.Counter(); run = collections.Counter(); on = {}; t_first = t_last = None; sw = collections.Counter()
for l in open(sys.argv[1], errors="replace"):
    m = re.match(r"\s*(.+)-(\d+)\s+\[(\d+)\]\s+\S+\s+([\d.]+): (\w+): (.*)", l)
    if not m: continue
    comm, pid, cpu, t, name, rest = m[1].strip(), m[2], m[3], float(m[4]) * 1000, m[5], m[6]; t_first = t_first or t; t_last = t
    if name == "sched_switch":
        q = re.match(r"prev_comm=(.*) prev_pid=(\d+) .*prev_state=(\S+) ==> next_comm=(.*) next_pid=(\d+)", rest)
        if not q: continue
        if q[2] in on: d = t - on.pop(q[2]); run[q[1]] += d; ev.append((t, q[1], "runs until here %.2f ms, then %s" % (d, "waits" if q[3][0] != "R" else "must give way")))
        on[q[5]] = t; ev.append((t, q[4], "RUN"))
    elif name == "sys_enter":
        q = re.match(r"NR (\d+) \(([^)]*)\)", rest); 
        if not q: continue
        a = q[2].split(", "); n = sysn.get(q[1], q[1]); 
        if n == "ioctl": n = names.get(int(a[1], 16) & 255, "ioctl %x" % int(a[1], 16))
        ent[pid] = (t, n)
    elif name == "sys_exit":
        if pid in ent:
            t0, n = ent.pop(pid); tot[(comm, n)] += t - t0; cnt[(comm, n)] += 1
            if t - t0 > 0.3 or n in ("DIRTYFB", "EXECBUFFER", "WAIT", "ATOMIC", "PAGE_FLIP"): ev.append((t0, comm, "  %s starts (%.2f ms)" % (n, t - t0)))
    elif name.startswith("virtio_gpu") or name.startswith("drm_"): ev.append((t, comm, name + " " + rest[:110]))
span = t_last - t_first; print("%.0f ms recorded" % span)
for c, d in run.most_common(8): print("%-16s runs %.0f%%" % (c, 100 * d / span))
for (c, n), d in tot.most_common(24): print("%-16s %-12s %5d times, %.1f%% of the time, %.2f ms each" % (c, n, cnt[(c, n)], 100 * d / span, d / cnt[(c, n)]))
ev.sort(key=lambda x: x[0]); a = t_first + span * 0.5; b = a + float(sys.argv[2]); k = 0
for t, c, w in ev:
    if a <= t <= b and k < 260: print("%8.2f %-15s %s" % (t - a, c, w)); k += 1
X
T=/sys/kernel/tracing
w() { n=$1; e=$2; ms=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\$e $* > Z:\\tmp\\o.txt" > g.txt 2> e.txt & J=$!
  sleep 20; q=; for i in $(pgrep -f "$e"); do for t in /proc/$i/task/*; do [ "$(cat $t/comm 2>/dev/null)" = wined3d_cs ] && q=${t##*/}; done; done; X=$(pgrep -x Xorg | head -1); W=$(pgrep -x xfwm4 | head -1); echo "wined3d_cs $q, Xorg $X, xfwm4 $W"
  sudo -n sh -c "echo 0 > $T/tracing_on; echo > $T/trace; echo 16000 > $T/buffer_size_kb; echo 'common_pid == $q || common_pid == $X || common_pid == $W' > $T/events/raw_syscalls/filter; echo 1 > $T/events/raw_syscalls/enable; echo 'prev_comm == \"wined3d_cs\" || next_comm == \"wined3d_cs\" || prev_comm == \"Xorg\" || next_comm == \"Xorg\" || prev_comm == \"xfwm4\" || next_comm == \"xfwm4\"' > $T/events/sched/sched_switch/filter; echo 1 > $T/events/sched/sched_switch/enable; echo 1 > $T/events/virtio_gpu/enable; echo 1 > $T/events/drm/enable; echo 1 > $T/tracing_on; sleep 2; echo 0 > $T/tracing_on; cat $T/trace > /tmp/tr.txt; echo 0 > $T/events/enable; echo > $T/trace; chmod a+r /tmp/tr.txt"
  wc -l tr.txt; python3 tl.py tr.txt $ms; wait $J; tr -d '\r' < o.txt | tail -3; echo "end $(up)"; pkill -9 -f "$e"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w few scene932.exe 50 40 300 100 0
w scene scene932.exe 160 40 1400 300 100
sudo -n sync; sudo -n poweroff
