# In the installed Mint: many connections at once, then Valve's Steam client up to its sign-in window (no account)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
wget -qO many.py $H/many.py; python3 many.py > c.txt 2>&1; post c.txt connections
if ! command -v steam > /dev/null; then
  { echo "start $(up)"; for u in https://repo.steampowered.com/steam/archive/stable/steam_latest.deb https://cdn.fastly.steamstatic.com/client/installer/steam.deb; do wget -q -O steam.deb $u && break; done; ls -l steam.deb
    sudo -n apt-get update 2>&1 | tail -1; sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y ./steam.deb libgl1-mesa-dri:i386 libgl1:i386 2>&1 | grep -i "newly installed\|need to get\|disk space\|^E:\|error" | cut -c1-200; echo "installed $(up)"; } > a.txt 2>&1; post a.txt steam-install
fi
# what the starter of Steam would ask for in a terminal of its own
if [ ! -f deps.txt ]; then
  { echo "start $(up)"; sudo -n apt-get update 2>&1 | tail -1; sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y steam-libs-amd64 steam-libs-i386 xterm xdg-desktop-portal xdg-desktop-portal-gtk 2>&1 | grep -i "newly installed\|need to get\|^E:\|error\|unable" | cut -c1-200; echo "done $(up)"; } > deps.txt 2>&1; post deps.txt steam-libs
fi
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
T0=$(up); echo "steam started at $T0" > s.txt; (steam > steamlog.txt 2>&1 &)
L=; n=0; seen=0
while [ $n -lt ${MAX:-1500} ]; do sleep 1; n=$((n+1)); W=$(wins)
  [ "$W" != "$L" ] && echo "$n s, $(up): $W" >> s.txt; L="$W"
  [ $((n % 30)) = 0 ] && echo "$n s: tcp $(ss -tan state established 2>/dev/null | tail -n +2 | wc -l) udp $(ss -uan 2>/dev/null | tail -n +2 | wc -l), $(free -m | awk 'NR>1 {print $1, $3}' | tr '\n' ' ')$(ps -eo pcpu,comm --sort=-pcpu | sed -n '2,5p' | tr -s ' ' | tr '\n' ',')" >> s.txt
  [ $((n % 120)) = 0 ] && { post s.txt steam-start; : > s.txt; }
  case "$W" in *"Evaluating dependencies"*) [ $((n % 10)) = 5 ] && echo "waits for a key: $(tail -c 300 ~/.steam/steam/logs/bootstrap_log.txt 2>/dev/null | tr '\n' ' ')" >> s.txt;; esac
  case "$W" in *"Sign in to Steam"*|*"Steam Login"*) seen=$((seen+1)); [ $seen = 1 ] && echo "SIGN-IN WINDOW after $n s ($(up))" >> s.txt; [ $seen -gt ${STAY:-90} ] && break;; esac
done
post s.txt steam-start; tail -c 6000 steamlog.txt | cut -c1-220 > t.txt; post t.txt steam-log
{ free -m; swapon --show; df -h / | tail -1; sudo -n dmesg | grep -i "virtio_gpu\|balloon\|segfault\|out of memory\|\*ERROR" | tail -12; dpkg -l libc6 | tail -1; ls ~/.steam/debian-installation 2>/dev/null | tr '\n' ' '; } > e.txt 2>&1; post e.txt end
steam -shutdown > /dev/null 2>&1; sleep 15; sudo -n sync; sudo -n poweroff
