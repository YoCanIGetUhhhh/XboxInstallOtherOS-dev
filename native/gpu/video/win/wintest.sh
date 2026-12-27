# Windows programs under Wine: progs=a,b on the kernel command line. Read by xff.sh.
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=$(arg wd); [ -n "$WINEDEBUG" ] || export WINEDEBUG=-all
glxinfo -B 2>&1 | grep -i "renderer string\|version string" | sed 's/^/XFF glx: /'
glxinfo 2>/dev/null | grep -o "GL_[A-Z0-9]*_[a-z0-9_]*\(s3tc\|dxt\|rgtc\|bptc\|clear_texture\)[a-z0-9_]*" | sort -u | tr '\n' ' ' | sed 's/^/XFF ext /'; echo
E="$(arg ffenv)"; [ -n "$E" ] && export $(echo $E | tr ',' ' ')
cd /tmp
# direct=1: with the files that the app hands to Linux (the engine waits for the last one)
[ -n "$(arg direct)" ] && { export X3D_LOG=1; for n in d3d64 d3d32 wine64 wine32; do curl -s -o /dev/shm/xbox-vm-$n.dll http://10.0.2.2:8000/win/direct/$n.dll; done; ls -l /dev/shm | sed "s/^/XFF /"; }
for p in $(arg progs | tr ',' ' '); do
  curl -s -o $p.exe http://10.0.2.2:8000/win/$p.exe; say "start $p $(stat -c %s $p.exe)"
  timeout ${LIM:-$(arg lim)} wine /tmp/$p.exe $(arg args | tr ',' ' ') > /tmp/g.txt 2> /tmp/g.err & P=$!
  ( sleep ${SHOT:-$(arg shot)}; shot $p ) 2>/dev/null & Q=$!
  # ticks=8: CPU time of the threads for 8 seconds
  K=$(arg ticks); [ -n "$K" ] && ( sleep $(($(arg shot) + 3)); t() { for q in $(pgrep -f "$p.exe|wineserver|Xorg|xfwm4"); do for t in /proc/$q/task/*; do echo "$(basename $t) $(sed 's/.*(\(.*\)) \(.*\)/\2 \1/' $t/stat | awk '{print $12, $13, $NF}')"; done; done; }
    t > /tmp/t1; sleep $K; t > /tmp/t2; awk -v s=$K 'NR==FNR{u[$1]=$2; v[$1]=$3; next} ($1 in u) && $2+$3-u[$1]-v[$1] > 3*s/10*3 {printf "XFF cpu %-16s user %5.1f%%  system %5.1f%%\n", $4, ($2-u[$1])/s, ($3-v[$1])/s}' /tmp/t1 /tmp/t2 ) 2>/dev/null &
  wait $P; say "$p exit $?"; kill $Q 2>/dev/null
  tr -d '\r' < /tmp/g.txt | sed 's/^/XFF /'; head -c 5000 /tmp/g.err | sed 's/^/XFF err /'
done
sudo -n dmesg 2>/dev/null | grep -i "virtio_gpu\|segfault\|\*ERROR" | tail -8 | sed 's/^/XFF /'
