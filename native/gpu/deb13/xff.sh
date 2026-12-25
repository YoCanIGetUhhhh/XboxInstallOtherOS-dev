#!/bin/bash
# Runs in the desktop session: opens Firefox like a user, writes what happens and pictures of the screen to the serial port.
# Kernel arguments: ffenv=VAR=val,VAR2=val  dur=seconds  every=seconds between pictures  url=first page (default: what Firefox opens by itself)  comp=off  pre=seconds
exec > /dev/ttyS0 2>&1
up() { cut -d' ' -f1 /proc/uptime; }
say() { echo "XFF $(up) $*"; }
arg() { sed -n "s/.*\b$1=\([^ ]*\).*/\1/p" /proc/cmdline; }
shot() { import -window root -resize 50% -quality 60 /tmp/s.jpg 2>/tmp/import.err; say "SHOT $1 $(stat -c %s /tmp/s.jpg) $(head -c 200 /tmp/import.err)"; base64 -w 200 /tmp/s.jpg | sed 's/^/XFFSHOT /'; say "SHOTEND $1"; rm -f /tmp/s.jpg; }
say "session script"
for i in $(seq 300); do xdotool search --onlyvisible --class xfdesktop > /dev/null 2>&1 && break; sleep 0.2; done
say "desktop"; xset s off -dpms
sleep ${PRE:-$(arg pre)} 2>/dev/null || sleep 5
# script=http://10.0.2.2:8000/...: that is done in place of the rest
S=$(arg script); [ -n "$S" ] && { curl -s "$S" > /tmp/script.sh; . /tmp/script.sh; say END; sudo -n poweroff -f || systemctl poweroff -f -f; }
eglinfo -B 2>&1 | grep -i "renderer\|version" | sort -u | grep -v llvmpipe | head -8 | sed 's/^/XFF /'
glxinfo -B 2>&1 | grep -i "renderer string\|version" | head -8 | sed 's/^/XFF glx: /'
grep -i "glamor\|virgl\|modeset(0): .*DRI\|refus" /var/log/Xorg.0.log | cut -c1-140 | head -8 | sed 's/^/XFF /'
[ -n "$(arg comp)" ] && xfconf-query -c xfwm4 -p /general/use_compositing -s $([ "$(arg comp)" = off ] && echo false || echo true)
xfconf-query -c xfwm4 -l -v 2>/dev/null | grep -i "compositing\|vblank" | sed 's/^/XFF /'
xrandr | grep "\*" | sed 's/^/XFF mode /'
E="$(arg ffenv)"; [ -n "$E" ] && export $(echo $E | tr ',' ' ')
D=$(arg dur); D=${D:-90}; T=$(arg every); T=${T:-15}; U=$(arg url)
[ "$(arg prefs)" = test ] && { mkdir -p /tmp/profile; cp /opt/xff/user.js /tmp/profile/; X="--profile /tmp/profile"; }
shot 0
say "firefox-start"; T0=$(up)
firefox-esr $X $U > /tmp/ff.log 2>&1 &
last=; n=0; next=$T; moved=
while :; do
  s=$(awk -v a=$T0 -v b=$(up) 'BEGIN{printf "%d", b-a}'); [ $s -ge $D ] && break
  W=$(xdotool search --onlyvisible --class firefox 2>/dev/null | tail -1); N=$(xdotool getwindowname $W 2>/dev/null)
  [ "$W $N" != "$last" ] && { say "window '$W' title '$N'"; last="$W $N"; }
  [ $s -ge $next ] && { shot $s; next=$((next + T)); }
  # another page after a while
  G=$(arg then); [ -n "$G" ] && [ -z "$moved" ] && [ $s -ge $((D / 2)) ] && { moved=1; say "open $G"; firefox-esr $X $G > /dev/null 2>&1 & }
  grep -v "^$" /tmp/ff.log | tail -n +$((n + 1)) | head -20 | cut -c1-200 | sed "s/^/XFF ff: /"; n=$(grep -vc "^$" /tmp/ff.log)
  sleep 1
done
shot end
for p in $(pidof firefox-esr); do grep -qa contentproc /proc/$p/cmdline || echo "XFF main process $p graphics driver: $(grep -c "libgallium\|_dri.so" /proc/$p/maps) threads: $(cat /proc/$p/task/*/comm | sort | uniq -c | tr -s ' \n' ' ' | cut -c1-900)"; done
top -b -n 1 -w 150 | head -16 | tail -10 | sed 's/^/XFF top /'
sudo -n dmesg 2>/dev/null | grep -i "error\|fail\|virtio_gpu\|segfault" | tail -8 | sed 's/^/XFF /'
say END
sudo -n poweroff -f || systemctl poweroff -f -f
