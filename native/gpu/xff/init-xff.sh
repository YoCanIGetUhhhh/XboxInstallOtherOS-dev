#!/bin/busybox sh
# Firefox in a window, drawn by the virtual graphics card; pictures of the screen go to the serial port (native/gpu/xffshots.py)
/bin/busybox --install -s /usr/bin 2>/dev/null
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t devtmpfs dev /dev 2>/dev/null
mkdir -p /tmp /dev/shm /dev/pts /root /run /var/log /var/lib/xkb /tmp/.X11-unix; mount -t tmpfs tmp /tmp; mount -t tmpfs shm /dev/shm; mount -t devpts pts /dev/pts; mount -t tmpfs run /run
mkdir -p /tmp/.X11-unix; chmod 1777 /tmp /tmp/.X11-unix /dev/shm
exec > /dev/console 2>&1
export HOME=/root PATH=/usr/bin:/usr/sbin XDG_RUNTIME_DIR=/run DISPLAY=:0 MOZ_CRASHREPORTER_DISABLE=1 MOZ_DISABLE_AUTO_SAFE_MODE=1 LANG=C.UTF-8
up() { cut -d' ' -f1 /proc/uptime; }
say() { echo "XFF $(up) $*"; }
arg() { sed -n "s/.*\b$1=\([^ ]*\).*/\1/p" /proc/cmdline; }
insmod /virtio_dma_buf.ko; insmod /virtio-gpu.ko; sleep 1
dmesg | grep -i "virgl\|features" | tail -2
ldconfig 2>/dev/null; fc-cache 2>/dev/null
cat > /tmp/x.conf <<'X'
Section "ServerFlags"
 Option "AutoAddDevices" "false"
 Option "AutoEnableDevices" "false"
 Option "BlankTime" "0"
EndSection
Section "Device"
 Identifier "gpu"
 Driver "modesetting"
 Option "kmsdev" "/dev/dri/card0"
EndSection
X
Xorg :0 -config /tmp/x.conf -noreset -logfile /tmp/xorg.log > /tmp/xorg.out 2>&1 &
for i in $(seq 100); do [ -S /tmp/.X11-unix/X0 ] && break; sleep 0.2; done; sleep 1
say "X $(grep -i "glamor X acceleration\|glamor initialized\|refusing\|(EE)" /tmp/xorg.log | head -3 | cut -c1-120 | tr '\n' '|')"
[ -n "$(arg wm)" ] && { xfwm4 --compositor=$(arg comp) $(arg wmargs) > /tmp/wm.log 2>&1 & sleep 3; say "window manager $(grep -v "^$" /tmp/wm.log | head -3 | cut -c1-150 | tr '\n' '|') threads $(cat /proc/$(pidof xfwm4)/task/*/comm | sort | uniq -c | tr -s ' \n' ' ')"; }
P=/root/profile; mkdir -p $P; cp /user.js $P/
[ -n "$(arg ffgpu)" ] && echo 'user_pref("gfx.webrender.all", true); user_pref("gfx.x11-egl.force-enabled", true);' >> $P/user.js
[ "$(arg info)" = 2 ] && {
  es2_info > /tmp/es.txt 2>&1; grep -i "GL_VERSION\|GL_RENDERER" /tmp/es.txt | sed 's/^/XFF es /'
  sed -n '/GL_EXTENSIONS/,$p' /tmp/es.txt | tr ',' '\n' | tr -d ' ' | grep "^GL_" | sort -u | tr '\n' ' ' | fold -w 900 | sed 's/^/XFFES /'; echo
  glxinfo -s > /tmp/gl.txt 2>&1; sed -n '/OpenGL extensions/,/^$/p' /tmp/gl.txt | tr ',' '\n' | tr -d ' ' | grep "^GL_" | sort -u | tr '\n' ' ' | fold -w 900 | sed 's/^/XFFGL /'; echo
  glxinfo -l | grep "GL_MAX_SAMPLES\|GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS\|GL_MAX_COLOR_ATTACH\|GL_MAX_3D\|GL_MAX_ARRAY" | sort -u | sed 's/^ */XFF limit /'; }
[ -n "$(arg info)" ] && { eglinfo -B 2>&1 | grep -i "renderer\|version\|vendor" | sort -u | head -12 | sed 's/^/XFF /'; glxinfo -B 2>&1 | grep -i "renderer\|version\|error" | head -8 | sed 's/^/XFF glx: /'; }
shot() { import-im6.q16 -window root -resize 50% -quality 60 /tmp/s.jpg 2>/tmp/import.err; say "SHOT $1 $(stat -c %s /tmp/s.jpg) $(head -c 200 /tmp/import.err)"; base64 -w 200 /tmp/s.jpg | sed 's/^/XFFSHOT /'; say "SHOTEND $1"; rm -f /tmp/s.jpg; }
E="$(arg ffenv)"; [ -n "$E" ] && export $(echo $E | tr ',' ' ')
D=$(arg dur); D=${D:-90}; T=$(arg every); T=${T:-15}
say "firefox-start"; T0=$(up)
firefox --new-instance --no-remote --profile $P --width 1200 --height 680 file:///page.html > /tmp/ff.log 2>&1 &
last=; n=0; next=$T
while :; do
  s=$(awk -v a=$T0 -v b=$(up) 'BEGIN{printf "%d", b-a}'); [ $s -ge $D ] && break
  W=$(xdotool search --onlyvisible --class firefox 2>/dev/null | tail -1); N=$(xdotool getwindowname $W 2>/dev/null)
  [ "$W $N" != "$last" ] && { say "window '$W' title '$N'"; last="$W $N"; }
  [ $s -ge $next ] && { shot $s; next=$((next + T)); }
  grep -v "^$" /tmp/ff.log | tail -n +$((n + 1)) | grep -v "pixbuf\|PIXBUF\|G_IS_OBJECT\|a11y" | head -20 | cut -c1-200 | sed "s/^/XFF ff: /"; n=$(grep -vc "^$" /tmp/ff.log)
  sleep 1
done
shot end
for p in $(pidof firefox firefox-bin); do grep -qa contentproc /proc/$p/cmdline || echo "XFF main process $p graphics driver: $(grep -c "libgallium\|_dri.so" /proc/$p/maps) threads: $(cat /proc/$p/task/*/comm | sort | uniq -c | tr -s ' \n' ' ' | cut -c1-900)"; done
for p in $(pidof firefox firefox-bin); do echo "XFF process $p $(tr '\0' ' ' < /proc/$p/cmdline | cut -c1-60) graphics driver: $(grep -c "libgallium\|_dri.so" /proc/$p/maps)"; done | head -8
dmesg | grep -i "error\|fail\|virtio_gpu\|segfault" | tail -5
say END
poweroff -f
