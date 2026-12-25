# How fast would a Direct3D 9 program be if Linux had nothing to do with the drawing?  The same scene with Wine's Direct3D and with a d3d9.dll that
# only keeps the states and writes the commands down.  Read by xff.sh.
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all; mkdir -p /tmp/n64 /tmp/n32; cd /tmp
curl -s -o n64/scene9.exe http://10.0.2.2:8000/win/scene9.exe; curl -s -o n32/scene932.exe http://10.0.2.2:8000/win/scene932.exe; wineboot -i > /dev/null 2>&1
run() { timeout 60 wine /tmp/$2 $3 $4 $5 $6 > g.txt 2>g.err; say "$1: $2 $3 $4 $5 $6: exit $?"; tr -d '\r' < g.txt | sed 's/^/XFF /'; grep -a "x3d" g.err | head -5 | sed 's/^/XFF err /'; }
for k in 1 2; do
  case $k in 2) curl -s -o n64/d3d9.dll http://10.0.2.2:8000/x3d/null_64.dll; curl -s -o n32/d3d9.dll http://10.0.2.2:8000/x3d/null_32.dll; export WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d9=n,b" X3D_LOG=1;; esac
  for a in "1000 100 300" "1000 0 0" "0 300 0"; do run "way $k" n64/scene9.exe 16 $a; done
  run "way $k" n32/scene932.exe 16 1000 100 300
done
