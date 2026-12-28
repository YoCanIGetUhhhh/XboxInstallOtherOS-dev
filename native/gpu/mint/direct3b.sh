# In the installed Mint, after the restart that came while a game was running
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
for p in full932 d3d9test32; do wget -qO $p.exe $H/win/$p.exe; done
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
{ echo "from $(up)"; timeout 200 $P cmd /c "Z:\\tmp\\d3d9test32.exe > Z:\\tmp\\a.txt" > /dev/null 2>&1; tr -d '\r' < a.txt | grep -v "^OK"; timeout 100 $P cmd /c "Z:\\tmp\\full932.exe 800 600 15 > Z:\\tmp\\b.txt" > /dev/null 2>&1; tr -d '\r' < b.txt; echo "end $(up)"; } > r.txt 2>&1; post r.txt after-restart
sudo -n sync; sudo -n poweroff
