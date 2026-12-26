# Do the settings that the app hands over at the start reach the programs?  And what does the setting for Steam cost in memory?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
V="PROTON\|GLIBC_TUN"
{ systemctl --version | head -1; ls -l /etc/profile.d/xbox-vm.sh /run/xbox-vm /run/environment.d; systemctl status systemd-tmpfiles-setup --no-pager 2>&1 | grep -i "active\|fail\|error"; journalctl -b --no-pager 2>/dev/null | grep -i "credential\|tmpfiles" | head -5
  echo "terminal: $(env | grep "$V" | tr '\n' ' ')"; for p in xfce4-panel xfdesktop wrapper-2.0; do echo "$p: $(tr '\0' '\n' < /proc/$(pgrep -x $p | head -1)/environ | grep "$V" | tr '\n' ' ')"; done
  echo "services of the user: $(systemctl --user show-environment | grep "$V" | tr '\n' ' ')"; } > r.txt 2>&1; post r.txt env
mem() { echo "$1 at $(up) s: $(free -m | awk '/Mem/{print "used " $3 ", free " $4 ", cache " $6} /Swap/{print "swap " $3}' | tr '\n' ' ')"; ps -eo rss,comm --sort=-rss | awk 'NR>1{s[$2]+=$1} END{for (i in s) print s[i], i}' | sort -rn | head -12 | awk '{printf "%s %d, ", $2, $1/1024}'; echo; }
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
while [ $(up) -lt 150 ]; do sleep 2; done; mem "desktop" > r.txt 2>&1; post r.txt desktop
{ (gtk-launch steam > /dev/null 2>&1 &); k=0; while [ $k -lt 400 ]; do sleep 1; k=$((k+1)); case "$(wins)" in *"Sign in to Steam"*) break;; esac; done; echo "sign-in window after $k s: $(wins)"; sleep 30; for p in $(pgrep -x steam | head -1); do echo "steam: $(tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep "$V" | tr '\n' ' ')"; done; mem "with Steam"
  steam -shutdown > /dev/null 2>&1; sleep 25; pkill -9 -x steam; pkill -9 steamwebhelper; sleep 5; mem "without Steam"; } > r.txt 2>&1; post r.txt steam
{ (firefox http://10.0.2.2:8000/page.html > /dev/null 2>&1 &); sleep 60; mem "with Firefox"; (thunar > /dev/null 2>&1 &); (libreoffice --norestore > /dev/null 2>&1 &); sleep 60; mem "with Firefox, files, LibreOffice"; } > r.txt 2>&1; post r.txt more
sudo -n sync; sudo -n poweroff
