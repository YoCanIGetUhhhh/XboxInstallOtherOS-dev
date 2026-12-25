# In the installed Mint: Windows test programs, then videos in Firefox like in games.sh.  When does the picture on the host stand still, and who waits?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all
look() { echo "=== $1 at $(up) $(date +%T)"; sudo -n sh -c 'for d in /sys/kernel/debug/dri/*/; do [ -f $d/virtio-gpu-irq-fence ] && cat $d/virtio-gpu-irq-fence; done | sort -u; grep -i virtio0 /proc/interrupts | tr -s " "'
  for n in Xorg xfwm4 xfdesktop xfce4-panel; do for p in $(pidof $n); do for t in /proc/$p/task/$p; do echo "$n $(cat $t/comm) $(grep State $t/status | cut -f2) $(cat $t/wchan 2>/dev/null) $(awk '{print $14, $15}' $t/stat)"; done; done; done
  xrandr | grep -o "current [0-9]* x [0-9]*"; xprop -root _NET_ACTIVE_WINDOW; }
full() { sudo -n sh -c 'for n in Xorg xfwm4; do for p in $(pidof $n); do for t in /proc/$p/task/*; do echo "--- $n $(cat $t/comm)"; cat $t/stack; done; done; done; for p in /proc/[0-9]*; do grep -q "State:.D" $p/status 2>/dev/null && { echo "--- D $(cat $p/comm)"; cat $p/stack; }; done; for d in /sys/kernel/debug/dri/*/; do [ -f $d/state ] && { echo $d; head -60 $d/state; }; done; dmesg | tail -15' 2>/dev/null; }
clock() { (xfce4-terminal --disable-server -T "$1" --geometry 60x16+200+200 -x sh -c 'for i in $(seq 24); do date; sleep 0.5; done' > /dev/null 2>&1 &); sleep 5; look "$1" > a.txt 2>&1; full >> a.txt 2>&1; post a.txt look; sleep 9; }
clock "start"
for p in gltest32 d3d9test32 ddtest32 "scene932 30 1000 100 300"; do set -- $p
  wget -qO $1.exe $H/win/$1.exe; { echo "$p from $(up)"; timeout 150 wine /tmp/$1.exe $2 $3 $4 $5 2>/dev/null | tr -d '\r' | tail -1; echo "end $(up)"; } > r.txt 2>&1; post r.txt $1; clock "after $1"
done
for d in ~/.mozilla/firefox/*/ ~/.config/mozilla/firefox/*/; do [ -f "$d/prefs.js" ] && ! grep -q aboutwelcome "$d/user.js" 2>/dev/null && printf 'user_pref("media.autoplay.default", 0);\nuser_pref("browser.aboutwelcome.enabled", false);\nuser_pref("datareporting.policy.dataSubmissionEnabled", false);\n' >> "$d/user.js"; done
for v in vp9_1080p30.webm h264_1080p30.mp4 av1_1080p30.mp4 vp9_1080p30.webm; do
  (firefox "$H/yt.html#$v" > f.txt 2>&1 &)
  for i in 1 2 3 4 5; do sleep 11; look "$v $i" > a.txt 2>&1; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); xprop -id $T WM_NAME >> a.txt 2>&1; post a.txt look; done
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4; clock "after $v"
done
sudo -n poweroff
