# In the installed Mint: which code runs while the Steam client starts, and why is it translated again (needs an engine with prof.py)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
mark() { wget -qO- --post-data=x "$H/mark/$1" > /dev/null; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
echo 0 | sudo -n tee /proc/sys/kernel/randomize_va_space > /dev/null
sudo -n grep -i ' [tw] ' /proc/kallsyms > k.txt; post k.txt file/kallsyms
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
mem() { echo "$1 $(up): $(awk '/^(MemFree|MemAvailable|Cached|Mapped|AnonPages|Shmem|SwapFree):/{printf "%s %d  ", $1, $2/1024}' /proc/meminfo) $(awk '/^(pgmajfault|compact_migrate_scanned|pgmigrate_success|compact_success|pgsteal_kswapd|workingset_refault_file|thp_fault_alloc|thp_file_alloc|pswpout|pswpin) /{printf "%s %s  ", $1, $2}' /proc/vmstat)"; }
maps() { for p in $(pgrep -f "$1"); do { cat /proc/$p/task/*/comm 2>/dev/null | sort -u | tr '\n' ',' | sed 's/^/# /'; echo; grep ' r.xp ' /proc/$p/maps 2>/dev/null; } > m.txt; [ -s m.txt ] && post m.txt file/maps-$p; done; }
{ for i in 1 2 3 4; do mark "start$i"; mem "before $i"; a=$(up); (steam > /tmp/log$i.txt 2>&1 &); k=0; while [ $k -lt 600 ]; do sleep 0.5; k=$((k+1)); case "$(wins)" in *"Sign in to Steam"*) break;; esac; done
    echo "start $i: $(echo "$(up) $a" | awk '{printf "%.1f", $1-$2}') s"; [ $i = 4 ] && maps steam; mark "-after$i"; sleep 6; steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 60 ]; do sleep 1; k=$((k+1)); done; pkill -x steam; sleep 4; done; mem end; } > r.txt 2>&1; post r.txt times
{ ls -la ~/.local/share/Steam/ubuntu12_64 ~/.local/share/Steam/steamrt64 2>/dev/null | head -60; find ~/.local/share/Steam -maxdepth 5 -name "var" 2>/dev/null | while read d; do echo "$d"; ls -la $d | head; done; grep -i "pressure\|bwrap\|copy\|runtime" /tmp/log4.txt | head -20 | cut -c1-300; } > r.txt 2>&1; post r.txt files
sudo -n sync; sudo -n poweroff
