# In the installed Mint, with Proton 10: several ways of drawing with Direct3D 9, each for more than two minutes, to compare the log with the one of a game
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in texup32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
for k in F A G E D C; do rm -f o.txt; { echo "$k from $(up)"; timeout 300 $P cmd /c "Z:\\tmp\\texup32.exe 128 $k > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  i=0; while [ $i -lt 290 ] && ! grep -q "TEXUP END" o.txt 2>/dev/null; do sleep 1; i=$((i+1)); done; tr -d '\r' < o.txt; echo "end $(up)"; pkill -9 -f texup32; pkill -9 wineserver; sleep 2; } > r.txt 2>&1; post r.txt "$k"; done
sudo -n sync; sudo -n poweroff
