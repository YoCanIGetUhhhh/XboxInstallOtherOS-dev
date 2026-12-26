# In the installed Mint: the Steam client is started five times (up to its sign-in window) and closed again
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
cpu() { awk '/^cpu /{print ($2+$3+$4+$7+$8)/100}' /proc/stat; }
{ for i in 1 2 3 4 5; do a=$(up); c=$(cpu); (steam > /tmp/log$i.txt 2>&1 &); k=0; while [ $k -lt 600 ]; do sleep 0.5; k=$((k+1)); case "$(wins)" in *"Sign in to Steam"*) break;; esac; done
    echo "start $i: $(echo "$(up) $a" | awk '{printf "%.1f", $1-$2}') s, $(echo "$(cpu) $c" | awk '{printf "%.1f", $1-$2}') s of CPU time"; sleep 6; steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 60 ]; do sleep 1; k=$((k+1)); done; pkill -x steam; sleep 4; done; } > r.txt 2>&1; post r.txt times
sudo -n sync; sudo -n poweroff
