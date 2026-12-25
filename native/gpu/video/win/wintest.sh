# Windows programs under Wine: progs=a,b on the kernel command line. Read by xff.sh.
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=$(arg wd); [ -n "$WINEDEBUG" ] || export WINEDEBUG=-all
glxinfo -B 2>&1 | grep -i "renderer string\|version string" | sed 's/^/XFF glx: /'
glxinfo 2>/dev/null | grep -o "GL_[A-Z0-9]*_[a-z0-9_]*\(s3tc\|dxt\|rgtc\|bptc\|clear_texture\)[a-z0-9_]*" | sort -u | tr '\n' ' ' | sed 's/^/XFF ext /'; echo
E="$(arg ffenv)"; [ -n "$E" ] && export $(echo $E | tr ',' ' ')
cd /tmp
for p in $(arg progs | tr ',' ' '); do
  curl -s -o $p.exe http://10.0.2.2:8000/win/$p.exe; say "start $p $(stat -c %s $p.exe)"
  timeout ${LIM:-$(arg lim)} wine /tmp/$p.exe > /tmp/g.txt 2> /tmp/g.err & P=$!
  ( sleep ${SHOT:-$(arg shot)}; shot $p ) 2>/dev/null & Q=$!
  wait $P; say "$p exit $?"; kill $Q 2>/dev/null
  tr -d '\r' < /tmp/g.txt | sed 's/^/XFF /'; head -c 5000 /tmp/g.err | sed 's/^/XFF err /'
done
sudo -n dmesg 2>/dev/null | grep -i "virtio_gpu\|segfault\|\*ERROR" | tail -8 | sed 's/^/XFF /'
