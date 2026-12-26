# In the installed Mint: do Windows games run with Proton (what Steam uses), without Vulkan?  First alone, then in the container
# that Steam puts around every game (umu-launcher does the same).  No Steam account is needed for this.
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases; mkdir -p ~/ge
{ echo "start $(up)"; wget -qO rel.json "https://api.github.com/repos/GloriousEggroll/proton-ge-custom/releases?per_page=100"; NEW=$(grep -o '"tag_name": *"GE-Proton[^"]*"' rel.json | head -1 | cut -d'"' -f4); echo "newest: $NEW"
  grep -o 'https://[^"]*GE-Proton[^"]*\.tar\.[a-z0-9]*"' rel.json | tr -d '"' | grep -v "sha\|aarch\|arm64" > urls.txt; head -3 urls.txt
  for u in $(grep "GE-Proton9-27" urls.txt | head -1) $(grep "GE-Proton10-" urls.txt | head -1) $(grep "/$NEW/" urls.txt | head -1); do f=~/ge/${u##*/}; wget -q -O $f "$u"; ls -l $f; echo "there $(up)"; tar xf $f -C ~/ge && rm $f; echo "unpacked $(up)"; done
  wget -qO umu.json "https://api.github.com/repos/Open-Wine-Components/umu-launcher/releases/latest"; U=$(grep -o 'https://[^"]*zipapp[^"]*tar' umu.json | head -1); echo "umu: $U"; wget -qO umu.tar "$U" && mkdir -p ~/umu && tar xf umu.tar -C ~/umu; find ~/umu -name umu-run; ls ~/ge; df -h / | tail -1; } > a.txt 2>&1; post a.txt proton-files
for p in d3d9test d3d9test32 ddtest32 scene9 scene932 gltest; do wget -qO $p.exe $H/win/$p.exe; done
export PROTON_USE_WINED3D=1 WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 UMU_ID=umu-default GAMEID=umu-default PROTONFIXES_DISABLE=1
# The programs write into a file, because Proton gives them a window of their own.  "run" of Proton does not wait for the program.
run() { # name, program and its arguments, how to start it
  n=$1; p=$2; shift 2; rm -f o.txt; { echo "$n from $(up)"; timeout 300 "$@" cmd /c "Z:\\tmp\\$p > Z:\\tmp\\o.txt" > g.txt 2> e.txt; echo "exit $?"
  k=0; while [ $k -lt 120 ] && ! grep -q "TEST PASS\|TEST FAIL\|END \|right, " o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done
  tr -d '\r' < o.txt > h.txt; echo "$(grep -c "^OK" h.txt) checks right, $(grep -c "^WRONG" h.txt) wrong"; grep "^WRONG" h.txt | head -12; grep "TEST\|speed\|per picture\|END" h.txt | tail -5; echo "end $(up)"; } > r.txt 2>&1; post r.txt $n; }
for v in $(ls ~/ge | sort -V); do
  export STEAM_COMPAT_DATA_PATH=$HOME/pfx-$v; mkdir -p $STEAM_COMPAT_DATA_PATH; P="$HOME/ge/$v/proton run"
  timeout 300 $P cmd /c echo hello > g.txt 2>&1; echo "$v ready $(up): $(grep hello g.txt)" > r.txt; post r.txt start
  run "$v-d3d9" d3d9test.exe $P; run "$v-d3d9-32" d3d9test32.exe $P; run "$v-ddraw-32" ddtest32.exe $P; run "$v-scene-32" "scene932.exe 30 300 300 100" $P
done
R=$(find ~/umu -name umu-run | head -1); export PROTONPATH=$HOME/ge/GE-Proton9-27 WINEPREFIX=$HOME/pfx-umu; unset STEAM_COMPAT_DATA_PATH
run "container-d3d9-32" d3d9test32.exe $R; run "container-ddraw-32" ddtest32.exe $R; run "container-scene-32" "scene932.exe 30 300 300 100" $R
{ free -m; df -h / | tail -1; sudo -n dmesg | grep -i "virtio_gpu\|segfault\|\*ERROR\|apparmor.*bwrap\|userns" | tail -8; } > d.txt 2>&1; post d.txt end
sudo -n sync; sudo -n poweroff
