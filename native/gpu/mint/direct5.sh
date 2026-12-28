# In the installed Mint: only the program that broke the engine
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in full932 d3d9test32 scene932; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export X3D_LOG=1 WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
w() { n=$1; rm -f o.txt; { echo "$n from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\$2 > Z:\\tmp\\o.txt" > g.txt 2> e.txt & k=0; while [ $k -lt 100 ] && ! grep -q "$3" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); [ $((k%5)) = 0 ] && { cat o.txt; grep -h "x3d:" g.txt e.txt | tail -5; } > r2.txt 2>&1 && post r2.txt $n-$k; done; tr -d '\r' < o.txt | grep -v "^OK"; echo "end $(up)"; pkill -9 -f "${2%% *}"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
w checks "d3d9test32.exe" "D3D9 TEST"; w scene "scene932.exe 15 1000 100 300" "^END"; w whole "full932.exe 640 480 15" "FULL END"; w window "full932.exe 640 480 15 w" "FULL END"
sudo -n sync; sudo -n poweroff
