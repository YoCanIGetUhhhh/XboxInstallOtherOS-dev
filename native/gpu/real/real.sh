# In the guest, read by xff.sh: real=duke,tropics on the kernel command line
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=$(arg wd); [ -n "$WINEDEBUG" ] || export WINEDEBUG=-all
glxinfo -B 2>&1 | grep -i "renderer string\|version string" | sed 's/^/XFF glx: /'
fetch() { curl -s http://10.0.2.2:8000/real/$1.tar | tar x -C /tmp && cd /tmp/$1 && say "$1 is here: $(du -sm . | cut -f1) MB"; }
threads() { for q in $(pgrep -f "$1"); do for t in /proc/$q/task/*; do echo "XFF thread $q $(basename $t) $(cat $t/comm 2>/dev/null) $(sudo -n cat $t/wchan 2>/dev/null) $(grep State $t/status 2>/dev/null | cut -f2)"; done; done | head -${2:-60}; }
# ended PID SECONDS NAME: does it end by itself?
ended() { local i; for i in $(seq $(($2 * 5))); do [ -d /proc/$1 ] || { say "$3 has ended after $((i / 5)) s"; return 0; }; sleep 0.2; done; say "$3 HANGS"; return 1; }
for p in $(arg real | tr ',' ' '); do
  say "=== $p"
  case $p in
  duke) fetch duke; ls | head -20 | sed 's/^/XFF file /'
    for k in 1 2; do
      wine duke3d.exe > /tmp/g.txt 2> /tmp/g.err & P=$!; say "duke started ($k)"
      for i in $(seq 100); do W=$(xdotool search --onlyvisible --name JFDuke3D 2>/dev/null | tail -1); [ -n "$W" ] && break; sleep 0.2; done; sleep 2; xdotool key Return; say "start pressed"
      for s in 8 8 9; do sleep $s; shot duke$k-$s; done; xdotool search --name "" getwindowname %@ 2>/dev/null | sort -u | head -12 | sed 's/^/XFF window /'
      xdotool key Up; sleep 1; shot key2-$k; xdotool key Return; sleep 2; shot quit$k; xdotool key y; say "duke: quit pressed"
      # the shareware version shows a few pages before it ends
      for i in 1 2 3 4 5 6; do sleep 2; [ -d /proc/$P ] || break; xdotool key space; done; shot pages$k
      ended $P 25 duke || { threads "duke3d|wineserver|Xorg|xfwm4"; shot hang$k; timeout 40 winedbg --command "bt all" $(timeout 20 winedbg --command "info proc" 2>/dev/null | grep -i duke3d.exe | awk '{print "0x"$1}') 2>&1 | head -150 | cut -c1-200 | sed 's/^/XFF bt /'; pkill -9 -f duke3d.exe; wineserver -k; }
      sleep 2; shot after$k; head -c 2500 /tmp/g.err | sed 's/^/XFF err /'; tail -5 duke3d.log 2>/dev/null | sed 's/^/XFF log /'
    done; cat duke3d.log 2>/dev/null | head -60 | sed 's/^/XFF log /'; head -40 duke3d.cfg | sed 's/^/XFF cfg /';;
  quit) # does the desktop come back after a game that swaps its buffers directly (no compositor, as in his Debian)?
    fetch duke; [ "$(arg comp)" = off ] && { xfconf-query -c xfwm4 -p /general/use_compositing -n -t bool -s false; sleep 3; say "compositor off"; }
    xrandr | grep "\*" | sed 's/^/XFF mode /'; XL=/var/log/Xorg.0.log; [ -f $XL ] || XL=$(ls /home/user/.local/share/xorg/Xorg.*.log 2>/dev/null | head -1); say "log $XL"; N=$(wc -l < $XL)
    for m in $(arg modes | tr ',' ' '); do
      printf '[Setup]\nSetupVersion = "3.4"\nForceSetup = 0\n\n[Screen Setup]\nScreenMode = 1\nScreenWidth = %s\nScreenHeight = %s\nScreenBPP = 32\n' ${m%x*} ${m#*x} > duke3d.cfg
      wine duke3d.exe > /tmp/g.txt 2> /tmp/g.err & P=$!; say "duke started ($m)"
      for i in $(seq 100); do W=$(xdotool search --onlyvisible --name JFDuke3D 2>/dev/null | tail -1); [ -n "$W" ] && break; sleep 0.2; done; sleep 3; xdotool key Return; say "start pressed"
      sleep 26; xrandr | grep "\*" | sed 's/^/XFF mode in the game /'; say "in the game $m"; sleep 4
      xdotool key Escape; sleep 1; xdotool key Up; sleep 1; xdotool key Return; sleep 2; xdotool key y; say "quit pressed"
      for i in 1 2 3 4 5 6 7 8; do sleep 2; [ -d /proc/$P ] || break; xdotool key space; done; ended $P 20 duke || { pkill -9 -f duke3d; wineserver -k; }
      sleep 1; xrandr | grep "\*" | sed 's/^/XFF mode after /'; say "after $m, desktop?"; sleep 5; shot x-after-$m; xdotool mousemove 600 400 click 3; say "menu opened"; sleep 6; shot x-menu-$m; xdotool key Escape; sleep 3
      tail -n +$((N + 1)) $XL | cut -c1-200 | sed 's/^/XFF X /' | head -40; N=$(wc -l < $XL)
      say "next"; done;;
  fast) # a game that draws as fast as it can (no waiting for the screen), quits, and the desktop has to come back; compositor off
    fetch duke; xfconf-query -c xfwm4 -p /general/use_compositing -n -t bool -s false; sleep 3; say "compositor off"
    XL=/var/log/Xorg.0.log; [ -f $XL ] || XL=$(ls /home/user/.local/share/xorg/Xorg.*.log 2>/dev/null | head -1)
    look() { sleep 3; say "after $1, desktop?"; shot after-$1; xdotool mousemove 600 400 click 3; sleep 4; shot menu-$1; xdotool key Escape; sleep 2; grep -i "dirty\|flip\|(EE)\|fail" $XL | tail -5 | cut -c1-200 | sed 's/^/XFF X /'; }
    export vblank_mode=0
    for k in $(seq $(arg times)); do
      glxgears -fullscreen > /tmp/gg.txt 2>&1 & P=$!; sleep 8; [ $((k % 2)) = 0 ] && kill -9 $P || xdotool key Escape; sleep 1; kill -9 $P 2>/dev/null; tail -1 /tmp/gg.txt | sed 's/^/XFF gears /'; look gears$k
    done
    for k in $(seq $(arg times)); do
      wine duke3d.exe > /tmp/g.txt 2> /tmp/g.err & P=$!; say "duke started ($k)"
      for i in $(seq 100); do W=$(xdotool search --onlyvisible --name JFDuke3D 2>/dev/null | tail -1); [ -n "$W" ] && break; sleep 0.2; done; sleep 3; xdotool key Return; sleep 22; say "in the game $k"
      if [ $((k % 2)) = 1 ]; then xdotool key Escape; sleep 1; xdotool key Up; sleep 1; xdotool key Return; sleep 2; xdotool key y; for i in 1 2 3 4 5 6 7 8; do sleep 2; [ -d /proc/$P ] || break; xdotool key space; done; ended $P 10 duke || { pkill -9 -f duke3d; wineserver -k; }
      else pkill -9 -f duke3d.exe; say "killed"; fi; look duke$k
    done;;
  flips) # programs that switch the screen between their own buffers and end in the middle of it; without the compositor
    xfconf-query -c xfwm4 -p /general/use_compositing -n -t bool -s false; sleep 3; XL=/var/log/Xorg.0.log; O=$(xrandr | awk '/ connected/{print $1}'); say "output $O"
    st() { sudo -n cat /sys/kernel/debug/dri/0/state 2>/dev/null | grep -m3 "fb=\|crtc-pos\|allocated by" | tr '\n\t' '  '; }
    n=0; for r in $(seq $(arg times)); do for k in kill esc mode late; do n=$((n + 1))
      case $k in mode|late) xrandr --output $O --mode 1024x768; sleep 0.5;; esac
      glxgears -fullscreen > /tmp/gg.txt 2>&1 & P=$!; sleep 5.6; a=$(st)
      case $k in kill|mode) kill -9 $P;; esc) xdotool key Escape;; late) xrandr --output $O --mode 1280x720; kill -9 $P;; esac
      [ $k = mode ] && xrandr --output $O --mode 1280x720; sleep 0.3; kill -9 $P 2>/dev/null
      sleep 1.2; xdotool mousemove 640 300 click 3; sleep 1.5; say "round $n $k: $(grep -o "= .*" /tmp/gg.txt | head -1); before $a; now $(st)"; sleep 1.5; xdotool key Escape; sleep 0.5
    done; done; grep -i "dirty\|flip\|present" $XL | tail -8 | cut -c1-200 | sed 's/^/XFF X /';;
  heaven) fetch heaven; find . -maxdepth 2 | head -60 | sed 's/^/XFF file /'; cd bin
    for v in $(arg video | tr ',' ' '); do
      wine $(ls | grep -i "^heaven.*exe" | head -1) -project_name Heaven -data_path ../ -engine_config ../data/heaven_4.0.cfg -system_script heaven/unigine.cpp -sound_app null -video_app $v -video_multisample 0 -video_fullscreen 0 -video_mode -1 -video_width 1024 -video_height 640 -extern_define ,RELEASE,LANGUAGE_EN,QUALITY_LOW,TESSELLATION_DISABLED > /tmp/g.txt 2> /tmp/g.err & P=$!
      for i in $(seq 1 14); do sleep 14; [ -d /proc/$P ] || break; shot heaven-$v-$i; done; ended $P 3 heaven || { threads "eaven" 20; pkill -9 -f eaven; wineserver -k; }
      tail -c 3000 /tmp/g.txt | tr -d '\r' | sed 's/^/XFF out /'; head -c 3000 /tmp/g.err | sed 's/^/XFF err /'; find /home/user/Heaven /home/user/.wine/drive_c/users -iname "*.html" -newer /tmp/g.txt 2>/dev/null | head -3 | while read f; do echo "XFF file $f"; sed 's/<[^>]*>//g' "$f" | grep -v "^ *$" | tail -60 | sed 's/^/XFF log /'; done; sleep 2
    done;;
  tropics|sanctuary) fetch $p; find . -maxdepth 2 | head -40 | sed 's/^/XFF file /'
    X=$(find . -iname "$p.exe" | head -1); cd "$(dirname "$X")"; say "$X"; D=../; [ -d data ] && D=./
    for v in $(arg video | tr ',' ' '); do
      wine $(basename "$X") -video_app $v -sound_app null -video_vsync 0 -video_multisample 0 -data_path ./ -engine_config ../data/unigine.cfg -system_script $p/unigine.cpp -video_width ${VW:-1024} -video_height ${VH:-768} -video_fullscreen 0 -extern_define PHORONIX,RELEASE > /tmp/g.txt 2> /tmp/g.err & P=$!
      for i in $(seq 1 ${SHOTS:-10}); do sleep 12; [ -d /proc/$P ] || break; shot $p-$v-$i; done; ended $P 5 $p || { threads "$p" 20; pkill -9 -f $p; wineserver -k; }
      tail -c 3000 /tmp/g.txt | tr -d '\r' | sed 's/^/XFF out /'; head -c 3000 /tmp/g.err | sed 's/^/XFF err /'; find . .. -maxdepth 2 -iname "*log*" -newer "$X" 2>/dev/null | head -4 | while read f; do echo "XFF file $f"; tail -c 3000 "$f" | tr -d '\r' | sed 's/^/XFF log /'; done; sleep 2
    done;;
  esac
done
sudo -n dmesg 2>/dev/null | grep -i "virtio_gpu\|segfault\|\*ERROR\|oom" | tail -8 | sed 's/^/XFF /'
