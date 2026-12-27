# In the installed Mint: the log line with the libraries (names of their files), for the way in which the wrapper of an old game shows its pictures
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
w() { n=$1; e=$2; s=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout $s $P cmd /c "Z:\\tmp\\$e $* > Z:\\tmp\\o.txt" > g.txt 2> e.txt & J=$!
  sleep 45; q=; for i in $(pgrep -f "$e"); do for t in /proc/$i/task/*; do [ "$(cat $t/comm 2>/dev/null)" = wined3d_cs ] && q=${t##*/}; done; done; echo "wined3d_cs $q"; for k in 1 2; do sudo -n timeout 3 strace -c -p $q 2>&1 | grep -v "^strace\|^---\|^%" | head -9; sleep 30; done
  wait $J; tr -d '\r' < o.txt | tail -3; echo "end $(up)"; pkill -9 -f "$e"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w wrap wrap32.exe 150 130 9
sudo -n sync; sudo -n poweroff
