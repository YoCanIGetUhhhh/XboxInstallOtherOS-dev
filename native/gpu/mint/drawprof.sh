# In the installed Mint: what does Linux do while a program draws with Direct3D 9 (many objects; a full picture as a texture)?  Needs an engine with prof.py
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
mark() { wget -qO- --post-data=x "$H/mark/$1" > /dev/null; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
echo 0 | sudo -n tee /proc/sys/kernel/randomize_va_space > /dev/null
sudo -n grep -i ' [tw] ' /proc/kallsyms > k.txt; post k.txt file/kallsyms
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; uname -r; grep . /sys/kernel/mm/transparent_hugepage/enabled /sys/kernel/mm/transparent_hugepage/defrag /sys/kernel/mm/transparent_hugepage/hugepages-*/enabled; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
w() { n=$1; e=$2; s=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\$e $* > Z:\\tmp\\o.txt" > g.txt 2> e.txt & J=$!
  sleep 22; mark "$n"; f0=$(grep "^pgfault\|^ctxt" /proc/vmstat /proc/stat | tr '\n' ' '); q=$(pgrep -f "^Z:.*$e" | head -1); [ -z "$q" ] && q=$(pgrep -x "$e" | head -1); m0=$(grep "ctxt_sw" /proc/$q/status | tr '\n' ' '); i0=$(sudo -n cat /proc/$q/stat | cut -d' ' -f10,12,14,15)
  sleep $s; echo "$f0 -> $(grep "^pgfault\|^ctxt" /proc/vmstat /proc/stat | tr '\n' ' ')"; echo "process $q: faults and times (minor, major, user, system) $i0 -> $(sudo -n cat /proc/$q/stat | cut -d' ' -f10,12,14,15); $m0 -> $(grep "ctxt_sw" /proc/$q/status | tr '\n' ' ')"
  mark "-end$n"; [ -n "$q" ] && { which strace; sudo -n timeout 4 strace -c -f -p $q 2>&1 | head -30; }; wait $J; tr -d '\r' < o.txt | tail -9; echo "end $(up)"; pkill -9 -f "$e"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w scene scene932.exe 25 60 1400 300 100
w fewer scene932.exe 25 60 500 0 0
w wrap wrap32.exe 25 12 9
sudo -n sync; sudo -n poweroff
