# In the installed Mint: names of places in Linux that his logs show, interrupts per second while a game runs, and who sets the reading ahead
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
sudo -n cat /proc/kallsyms > k.txt
python3 - > r.txt 2>&1 <<'P'
import bisect
s = sorted((int(l.split()[0], 16), l.split()[2]) for l in open('/tmp/k.txt') if l.split()[1] in 'tTwW' and len(l.split()) == 3)
at = dict((n, a) for a, n in s); base = at['entry_SYSCALL_64']; keys = [a for a, n in s]
for o in (0x3fef7f, 0xe70, 0xe73, 0x3fe0f2, 0x1740f7f, 0x836f7f, 0x3fe0d2, 0x580f7f, 0x57add0, 0x420550, 0x3fe0a2, 0x1a30, 0x1757691, 0x1747f7f, 0x1745f7f, 0x1744903):
    i = bisect.bisect_right(keys, base + o) - 1; print("Linux+%x = %s+%x" % (o, s[i][1], base + o - s[i][0]))
P
{ uname -r; grep -h "CONFIG_HZ=\|CONFIG_NO_HZ_FULL=\|CONFIG_PREEMPT[A-Z_]*=\|CONFIG_LRU_GEN" /boot/config-$(uname -r); cat /sys/kernel/debug/sched/preempt 2>/dev/null; sudo -n cat /sys/kernel/debug/sched/preempt; cat /proc/cmdline; grep -rn "read_ahead" /etc/udev /usr/lib/udev /etc/tmpfiles.d /usr/lib/tmpfiles.d /etc/sysctl.d /usr/lib/sysctl.d /etc/default /usr/lib/tuned 2>/dev/null | head; cat /sys/block/vda/queue/read_ahead_kb; cat /sys/devices/system/clocksource/clocksource0/current_clocksource; dmesg 2>/dev/null | grep -i "lapic\|timer\|x2apic" | head -20; sudo -n dmesg | grep -i "lapic\|x2apic\|tsc\|clockevent" | head -20; } >> r.txt 2>&1; post r.txt names
int() { grep "LOC\|RES\|CAL\|TLB\|IWI\|virtio\|snd" /proc/interrupts | awk '{s = 0; for (i = 2; i <= 4; i++) s += $i; n = $1; for (i = 5; i <= NF; i++) n = n "_" $i; print n, s}'; }
rate() { int > a.txt; sleep $1; int > b.txt; paste a.txt b.txt | awk -v t=$1 '$4 - $2 > t / 4 {printf "%s %.0f/s, ", substr($1, 1, 44), ($4 - $2) / t} END {print ""}'; }
{ echo "idle: $(rate 10)"; (sh -c 'while :; do :; done' & p=$!; sleep 10; kill $p) & echo "one busy program: $(rate 8)"; sleep 4; } > r.txt 2>&1; post r.txt interrupts
{ [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; wget -qO load932.exe $H/win/load932.exe; for p in calls32 mouse32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 PROTON_USE_XALIA=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
timeout 400 $P cmd /c echo hello > g.txt 2>&1
{ (timeout 200 $P cmd /c "Z:\\tmp\\load932.exe 60 8 400 300 plain > Z:\\tmp\\o.txt" > g.txt 2>&1 &); sleep 40; echo "game: $(rate 15)"; sleep 20; tr -d '\r' < o.txt | tail -2; } > r.txt 2>&1; post r.txt game
{ timeout 100 $P cmd /c "Z:\\tmp\\calls32.exe > Z:\\tmp\\o2.txt" > g.txt 2>&1; tr -d '\r' < o2.txt | head -60; } > r.txt 2>&1; post r.txt calls
sudo -n sync; sudo -n poweroff
