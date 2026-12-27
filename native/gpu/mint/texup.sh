# In the installed Mint, with Proton 10: Direct3D 9 test (also pieces with one colour), and what new textures and corners cost
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in d3d9test32 texup32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
w() { n=$1; e=$2; end=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 400 env "$@" $P cmd /c "Z:\\tmp\\$e > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 390 ] && ! grep -q "$end" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt; echo "end $(up)"; pkill -9 -f "${e%% *}"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w d3d9 "d3d9test32.exe" "D3D9 TEST" A=1
w texup "texup32.exe 1.5" "TEXUP END" A=1
w texup-glthread "texup32.exe 1" "TEXUP END" mesa_glthread=true
w texup-nocsmt "texup32.exe 1 cw" "TEXUP END" WINED3D_CONFIG=csmt=0x0
sudo -n sync; sudo -n poweroff
