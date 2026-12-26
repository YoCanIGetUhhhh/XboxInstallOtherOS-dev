# In the installed Mint: the steps for games with the Steam client, as far as they go without an account
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
wait_for() { k=0; while [ $k -lt $2 ]; do sleep 1; k=$((k+1)); case "$(wins)" in *"$1"*) echo "$1: window after $k s"; return;; esac; done; echo "$1: NO WINDOW after $k s: $(wins)"; }
stop() { steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 60 ]; do sleep 1; k=$((k+1)); done; echo "closed after $k s"; sleep 2; }
has() { for p in $(pgrep -x steam); do echo "  $p $(tr '\0' ' ' < /proc/$p/cmdline | cut -c1-80): $(tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep GLIBC_TUN)"; done; }
# 1. by hand in the terminal
{ (GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam > /tmp/s1.txt 2>&1 &); wait_for "Sign in to Steam" 400; sleep 5; has; stop; } > r.txt 2>&1; post r.txt by-hand
# 2. the entry in the menu, once and for all
{ grep -n "^Exec=" /usr/share/applications/steam.desktop; ls -l ~/Desktop ~/.local/share/applications 2>&1 | grep -i steam
  mkdir -p ~/.local/share/applications && sed 's|^Exec=|Exec=env GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 |' /usr/share/applications/steam.desktop > ~/.local/share/applications/steam.desktop
  grep -n "^Exec=" ~/.local/share/applications/steam.desktop; (gtk-launch steam > /tmp/s2.txt 2>&1 &); wait_for "Sign in to Steam" 400; sleep 5; has; stop; } > r.txt 2>&1; post r.txt menu
{ xrandr | head -30; } > r.txt 2>&1; post r.txt modes
# 3. Windows programs with Proton while the setting is there, alone and in the container of Steam
export GLIBC_TUNABLES=glibc.malloc.tcache_count=65535
G=https://github.com/GloriousEggroll/proton-ge-custom/releases; mkdir -p ~/ge
{ echo "start $(up)"; wget -qO rel.json "https://api.github.com/repos/GloriousEggroll/proton-ge-custom/releases?per_page=100"
  grep -o 'https://[^"]*GE-Proton[^"]*\.tar\.[a-z0-9]*"' rel.json | tr -d '"' | grep -v "sha\|aarch\|arm64" > urls.txt
  for u in $(grep "GE-Proton9-27" urls.txt | head -1) $(grep "GE-Proton10-" urls.txt | head -1); do f=~/ge/${u##*/}; wget -q -O $f "$u"; tar xf $f -C ~/ge && rm $f; echo "${u##*/} unpacked $(up)"; done
  wget -qO umu.json "https://api.github.com/repos/Open-Wine-Components/umu-launcher/releases/latest"; U=$(grep -o 'https://[^"]*zipapp[^"]*tar' umu.json | head -1); wget -qO umu.tar "$U" && mkdir -p ~/umu && tar xf umu.tar -C ~/umu; ls ~/ge; df -h / | tail -1; } > a.txt 2>&1; post a.txt proton-files
for p in d3d9test32 ddtest32 scene932; do wget -qO $p.exe $H/win/$p.exe; done
export PROTON_USE_WINED3D=1 WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 UMU_ID=umu-default GAMEID=umu-default PROTONFIXES_DISABLE=1
run() { # name, program and its arguments, how to start it
  n=$1; p=$2; shift 2; rm -f o.txt; { echo "$n from $(up)"; timeout 400 "$@" cmd /c "Z:\\tmp\\$p > Z:\\tmp\\o.txt" > g.txt 2> e.txt; echo "exit $?"
  k=0; while [ $k -lt 120 ] && ! grep -q "TEST PASS\|TEST FAIL\|END \|right, " o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done
  tr -d '\r' < o.txt > h.txt; echo "$(grep -c "^OK" h.txt) checks right, $(grep -c "^WRONG" h.txt) wrong"; grep "^WRONG" h.txt | head -5; grep "TEST\|speed\|per picture\|END" h.txt | tail -5; echo "end $(up)"; } > r.txt 2>&1; post r.txt $n; }
for v in $(ls ~/ge | sort -V); do
  export STEAM_COMPAT_DATA_PATH=$HOME/pfx-$v; mkdir -p $STEAM_COMPAT_DATA_PATH; P="$HOME/ge/$v/proton run"; echo "$v from $(up)" > r.txt
  timeout 400 $P cmd /c echo hello > g.txt 2>&1; echo "$v ready $(up): $(grep hello g.txt)" >> r.txt; post r.txt start
  run "$v-d3d9-32" d3d9test32.exe $P; run "$v-ddraw-32" ddtest32.exe $P
done
R=$(find ~/umu -name umu-run | head -1); export PROTONPATH=$HOME/ge/$(ls ~/ge | sort -V | tail -1) WINEPREFIX=$HOME/pfx-umu; unset STEAM_COMPAT_DATA_PATH
run "container-d3d9-32" d3d9test32.exe $R; run "container-ddraw-32" ddtest32.exe $R; run "container-scene-32" "scene932.exe 30 300 300 100" $R
{ free -m; df -h / | tail -1; sudo -n dmesg | grep -i "virtio_gpu\|segfault\|\*ERROR\|balloon" | tail -8; } > d.txt 2>&1; post d.txt end
sudo -n sync; sudo -n poweroff
