# In the installed Mint: a program that wants the mouse like a game does, and a hand that moves and clicks at the same time (Oblivion: the view jumped with each click)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
hand() { echo "$1" > a.txt; wget -qO- --post-file=a.txt $H/file/auto.txt > /dev/null; sleep 1; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; ls ~/ge; wget -qO mouse32.exe $H/win/mouse32.exe; ls -l mouse32.exe; xinput list; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTONFIXES_DISABLE=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-m; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-m
timeout 400 $P cmd /c echo hello > g.txt 2>&1
run() { hand "$2"; rm -f o.txt; { echo "$1 from $(up)"; timeout 300 $P cmd /c "Z:\\tmp\\mouse32.exe 9 own dinput warp raw clip dinput menu > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 200 ] && ! grep -q "MOUSE END" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt; echo "end $(up)"; hand "1 0"; } > r.txt 2>&1; post r.txt "$1"; pkill -9 -f mouse32; pkill -9 wineserver; sleep 3; }
run clicks-while-moving "1 3"
run clicks-between "1 1"
run clicks-while-moving-2 "1 3"
which xinput xev > r.txt; post r.txt end
sudo -n sync; sudo -n poweroff
