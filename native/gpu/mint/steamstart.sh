# In the installed Mint: how long does the Steam client need up to its sign-in window, and what makes that shorter?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
cpu() { awk '/^cpu /{print ($2+$3+$4+$7+$8)/100}' /proc/stat; }
stop() { steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 60 ]; do sleep 1; k=$((k+1)); done; pkill -x steam; sleep 3; }
one() { # name, then the command
  n=$1; shift; a=$(up); c=$(cpu); "$@" > /tmp/log-$n.txt 2>&1 & k=0; L=; w=
  while [ $k -lt 600 ]; do sleep 0.5; k=$((k+1)); W=$(wins); [ -z "$w" ] && case "$W" in *"|Steam|"*) w=$(up);; esac
    [ $((k % 4)) = 0 ] && L="$L $(cpu)"; case "$W" in *"Sign in to Steam"*) break;; esac; done
  b=$(up); d=$(cpu); echo "$n: $(echo "$b $a" | awk '{printf "%.1f", $1-$2}') s to the sign-in window (first window after $(echo "${w:-0} $a" | awk '{printf "%.1f", $1-$2}') s), $(echo "$d $c" | awk '{printf "%.1f", $1-$2}') s of CPU time; busy CPUs in steps of 2 s:$(echo "$c$L" | awk '{for (i=2;i<=NF;i++) printf " %.1f", ($i-$(i-1))/2.1}')"; sleep 6; stop; }
T=GLIBC_TUNABLES=glibc.malloc.tcache_count=65535; F="-noverifyfiles -nobootstrapupdate -skipinitialbootstrap -norepairfiles"
{ one warm steam; for i in 1 2 3; do one normal$i steam; one setting$i env $T steam; one fast$i steam $F; done; } > r.txt 2>&1; post r.txt times
{ tail -5 /tmp/log-fast1.txt | cut -c1-200; ls ~/.steam/steam/logs | tr '\n' ' '; echo; grep -h "Registering tool" ~/.steam/steam/logs/compat_log.txt 2>/dev/null | sed 's/.*Registering/Registering/' | sort -u; tail -5 ~/.steam/steam/logs/compat_log.txt; } > r.txt 2>&1; post r.txt tools
sudo -n sync; sudo -n poweroff
