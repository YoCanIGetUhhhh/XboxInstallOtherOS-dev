# Windows programs change the size of the screen and end.  Does the desktop go on after that?  A terminal shows the time, the runner takes pictures
# of what the Xbox would show, and the CPU time of the window manager says if it still draws.  Read by xff.sh.
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all; cd /tmp
for p in ddtest32 quitgame scene932; do curl -s -o $p.exe http://10.0.2.2:8000/win/$p.exe; done
tick() { for n in xfwm4 Xorg; do for q in $(pidof $n); do awk -v n=$n '{printf "%s %d ", n, $14 + $15}' /proc/$q/stat; done; done; }
fences() { sudo -n sh -c 'for d in /sys/kernel/debug/dri/*/; do [ -f $d/virtio-gpu-irq-fence ] && { cat $d/virtio-gpu-irq-fence; break; }; done'; }
look() {
  (timeout 9 xfce4-terminal --disable-server -T "AFTER $1" --geometry 60x12+${2}00+200 -x sh -c 'while :; do date; sleep 0.5; done' > /dev/null 2>&1 &); sleep 2.5
  a=$(tick); sleep 5; b=$(tick); say "after $1: before [$a] after 5 s [$b] $(fences) mode $(xrandr | grep -o 'current [0-9]* x [0-9]*')"
  set -- $a $b; [ "$2" = "$6" ] && { say "THE WINDOW MANAGER DOES NOT DRAW"; stuck; }; sleep 2.5
}
stuck() {
  sudo -n sh -c 'for n in Xorg xfwm4; do for p in $(pidof $n); do for t in /proc/$p/task/*; do echo "XFF stack $n $(cat $t/comm): $(cat $t/stack | sed "s/.*\] //; s/+0x.*//" | tr "\n" " ")"; done; done; done
  for d in /sys/kernel/debug/dri/*/; do [ -f $d/state ] && { head -70 $d/state | sed "s/^/XFF state /"; break; }; done; dmesg | tail -20 | sed "s/^/XFF dmesg /"'
  xprop -root 2>/dev/null | grep -i "active\|client_list" | sed 's/^/XFF /'
}
xfconf-query -c xfwm4 -lv 2>/dev/null | grep -i "vblank\|compos\|unredirect" | sed 's/^/XFF xfwm4 /'
wineboot -i > /dev/null 2>&1; look start 1
for k in 1 2 3; do
  timeout 60 wine ddtest32.exe > g.txt 2>/dev/null; say "ddtest $(grep -a TEST g.txt | tr -d '\r')"; grep -q PASS g.txt || tr -d '\r' < g.txt | head -30 | sed 's/^/XFF dd /'; look "ddtest $k" 2
  timeout 60 wine quitgame.exe 5 1024 768 3 > g.txt 2>/dev/null; say "quitgame $? $(tail -1 g.txt | tr -d '\r')"; look "quitgame $k" 4
  timeout 60 wine scene932.exe 6 300 100 0 > g.txt 2>/dev/null; say "scene $? $(tail -1 g.txt | tr -d '\r')"; look "scene $k" 6
done
