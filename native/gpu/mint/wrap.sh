# In the installed Mint: a program that draws like the wrapper of an old game (Direct3D 9 and 11), with Proton 10, on the graphics card
# (WineD3D) and without PROTON_USE_WINED3D=1 (DXVK, which only finds the software renderer here).
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; ls -l ~/p.tar.gz; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; ls ~/ge; ls /usr/share/vulkan/icd.d; wget -qO wrap32.exe $H/win/wrap32.exe; ls -l wrap32.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0; P="$HOME/ge/GE-Proton10-34/proton run"
run() { # name, seconds and parts, variables
  n=$1; a=$2; shift 2; rm -f o.txt; { echo "$n from $(up)"; timeout 500 env "$@" STEAM_COMPAT_DATA_PATH=$HOME/pfx-$n $P cmd /c "Z:\\tmp\\wrap32.exe $a > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 400 ] && ! grep -q "WRAP END" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); [ $k = 90 -o $k = 130 ] && { echo "threads:"; ps -eLo comm,pcpu | grep -i "llvmpipe\|dxvk\|wined3d\|wrap32" | sort | uniq -c | head -12; }; done
  tr -d '\r' < o.txt; echo "end $(up)"; } > r.txt 2>&1; post r.txt $n; pkill -9 -f wrap32; pkill -9 wineserver; sleep 3; }
mkdir -p ~/pfx-card ~/pfx-software ~/pfx-card2
timeout 400 env PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-card $P cmd /c echo hello > g.txt 2>&1
run card "4" PROTON_USE_WINED3D=1
run software "4 91" NOTHING=1
run card "4 91" PROTON_USE_WINED3D=1
sudo -n sync; sudo -n poweroff
