# In the installed Mint, with Proton 10: what a Direct3D 11 program gets, with the setting that the app hands over since build 91 and without it
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ env | grep "PROTON\|GLIBC\|WINE"; ls /usr/share/vulkan/icd.d; dpkg-query -W mesa-vulkan-drivers libvulkan1 lutris 2>&1; vulkaninfo --summary 2>&1 | grep -i "deviceName\|apiVersion\|driverInfo\|deviceType"; } > r.txt 2>&1; post r.txt vulkan
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in d3d11test d3d11test32 scene932; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0; unset PROTON_USE_WINED3D; P="$HOME/ge/GE-Proton10-34/proton run"
w() { n=$1; e=$2; end=$3; shift 3; rm -f o.txt; export STEAM_COMPAT_DATA_PATH=$HOME/pfx-$n; mkdir -p ~/pfx-$n; { echo "$n from $(up)"; timeout 500 env "$@" $P cmd /c "Z:\\tmp\\$e > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 490 ] && ! grep -q "$end" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt; echo "end $(up)"; grep -i "err\|fail\|skip\|vulkan\|llvm" g.txt e.txt | sort | uniq -c | head -20; pkill -9 -f "${e%% *}"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w before91 "d3d11test.exe 10 100" "D3D11 END" A=1
w since91 "d3d11test.exe 10 100" "D3D11 END" PROTON_USE_WINED3D=1
sudo -n sync; sudo -n poweroff
