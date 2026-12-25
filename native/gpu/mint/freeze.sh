# In the installed Mint: a video plays for some minutes; does the picture on the host stand still, and what do Xorg, xfwm4 and the graphics driver wait for?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintUpdate; pkill -f mintreport
sudo -n sh -c 'echo 1 > /proc/sys/kernel/sysrq; ls /sys/kernel/debug/dri; ls /sys/kernel/debug/dri/*/' > l.txt 2>&1; sudo -n cat /var/log/Xorg.0.log | grep -i "flip\|tear\|present\|modeset\|glamor" | head -40 >> l.txt; uname -a >> l.txt; dpkg -l xserver-xorg-core xfwm4 | tail -2 >> l.txt; post l.txt info
look() { echo "=== $1 at $(up)"; sudo -n sh -c 'for d in /sys/kernel/debug/dri/*/; do [ -f $d/virtio-gpu-irq-fence ] && { echo $d; cat $d/virtio-gpu-irq-fence; }; done; grep -i virtio /proc/interrupts | tr -s " "'
  for n in Xorg xfwm4; do for p in $(pidof $n); do for t in /proc/$p/task/*; do echo "$n $(cat $t/comm) $(grep State $t/status | cut -f2) $(cat $t/wchan 2>/dev/null) $(awk '{print $14, $15}' $t/stat)"; done; done; done; }
full() { sudo -n sh -c 'for n in Xorg xfwm4; do for p in $(pidof $n); do for t in /proc/$p/task/*; do echo "--- $n $(cat $t/comm)"; cat $t/stack; done; done; done; for p in /proc/[0-9]*; do grep -q "State:.D" $p/status 2>/dev/null && { echo "--- D $(cat $p/comm)"; cat $p/stack; }; done; for d in /sys/kernel/debug/dri/*/; do [ -f $d/state ] && { echo $d; head -60 $d/state; }; done; dmesg | tail -15' 2>/dev/null; }
(firefox "$H/yt.html#vp9_1080p30.webm" > f.txt 2>&1 &)
for i in $(seq 20); do sleep 12; look "video $i" > a.txt 2>&1; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); xprop -id $T WM_NAME >> a.txt 2>&1; post a.txt look; done
full > b.txt 2>&1; post b.txt full
pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 6; look "killed" > a.txt 2>&1; post a.txt look
(xfce4-terminal -T "AFTER THE VIDEO" --geometry 90x30+200+100 -x sh -c 'for i in $(seq 60); do date; sleep 1; done' &); sleep 20
look "terminal" > a.txt 2>&1; full >> a.txt 2>&1; post a.txt look
sudo -n poweroff
