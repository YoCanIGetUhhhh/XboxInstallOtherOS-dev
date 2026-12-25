#!/bin/bash
# Free programs from the internet for the test of real Windows games: get.sh <folder for the guest> name...
O=$1; shift; mkdir -p "$O" real-tmp; cd real-tmp
get() { curl -fsSL --retry 3 -A "Mozilla/5.0" -o "$2" "$1" && ls -l "$2" || echo "NOT FOUND: $1"; }
inno() { MSYS_NO_PATHCONV=1 timeout 300 ./$1 /VERYSILENT /SUPPRESSMSGBOXES /NORESTART "/DIR=$(cygpath -w "$PWD/$2")"; echo "$1 installed: $? $(du -sm $2 | cut -f1) MB"; }
for p in "$@"; do case $p in
  duke) get https://jonof.id.au/files/jfduke3d/jfduke3d-20260105-win.zip duke.zip; get https://www.jonof.id.au/files/jfduke3d/dn3dsw13.zip sw.zip
    7z x -y -oduke duke.zip > /dev/null; 7z x -y -osw sw.zip > /dev/null; find duke sw -type f | head -60
    S=$(find sw -iname "*.shr" | head -1); [ -n "$S" ] && 7z x -y -osw2 "$S" > /dev/null; G=$(find sw sw2 -iname "duke3d.grp" 2>/dev/null | head -1); echo "data: $G"
    E=$(dirname "$(find duke -iname "duke3d.exe" | head -1)"); cp "$G" "$E/duke3d.grp"; cp ../duke3d.cfg "$E/" 2>/dev/null; mv "$E" d3d-tmp; rm -rf duke; mv d3d-tmp duke; tar cf "$O/duke.tar" duke;;
  tropics) get https://assets.unigine.com/d/Unigine_Tropics-1.3.exe tropics.exe; inno tropics.exe tropics; find tropics -maxdepth 2 | head -40; tar cf "$O/tropics.tar" tropics;;
  sanctuary) get https://assets.unigine.com/d/Unigine_Sanctuary-2.3.exe sanctuary.exe; inno sanctuary.exe sanctuary; find sanctuary -maxdepth 2 | head -40; tar cf "$O/sanctuary.tar" sanctuary;;
  heaven) get https://assets.unigine.com/d/Unigine_Heaven-4.0.exe heaven.exe; inno heaven.exe heaven; find heaven -maxdepth 2 | head -40; cat heaven/heaven.bat 2>/dev/null; tar cf "$O/heaven.tar" heaven;;
  marks) curl -fsSL -A "Mozilla/5.0" https://benchmarks.ul.com/legacy-benchmarks | grep -oi 'href="[^"]*"' | grep -i "\.exe\|\.zip\|\.msi\|cloudfront" | sort -u | head -40;;
esac; done
ls -l "$O"
