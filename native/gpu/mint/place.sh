# In the installed Mint: windows with Direct3D 9 whose program does not know where they are (Oblivion while its film runs), then normal ones
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ sudo apt-get -qq update; sudo apt-get -qq install -y xdotool; [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; for p in full932 d3d9test32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; ls ~/ge; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 PROTON_USE_XALIA=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
timeout 400 $P cmd /c echo hello > g.txt 2>&1
wfor() { k=0; while [ $k -lt $3 ] && ! grep -q "$2" $1 2>/dev/null; do sleep 1; k=$((k+1)); done; }
run() { n=$1; shift; rm -f o.txt; { echo "$n from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\$* > Z:\\tmp\\o.txt" > g.txt 2>&1 & wfor o.txt "window:\|FULL END" 60; sleep 6; W=$(xdotool search --name "Direct3D 9" | tail -1); echo "really: $(xdotool getwindowgeometry $W | tr '\n' ' ')"; [ "$n" = moved ] && { xdotool windowmove $W 600 200; sleep 3; echo "moved: $(xdotool getwindowgeometry $W | tr '\n' ' ')"; }; echo "picture at $(up)"; wfor o.txt "FULL END" 60; tr -d '\r' < o.txt; } > r.txt 2>&1; post r.txt $n; }
run deaf full932.exe 640 480 16 w deaf
run moved full932.exe 480 360 20 w deaf
run normal full932.exe 640 480 12 w
run whole full932.exe 800 600 12
rm -f o.txt; { timeout 200 $P cmd /c "Z:\\tmp\\d3d9test32.exe > Z:\\tmp\\o.txt" > g.txt 2>&1; tr -d '\r' < o.txt | grep -v "^OK"; } > r.txt 2>&1; post r.txt checks
sudo -n sync; sudo -n poweroff
