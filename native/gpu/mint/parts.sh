# In the installed Mint: does the log say in which libraries the time of a program goes?  Known programs: one that draws a lot with Direct3D 9,
# one that computes, the Steam client, Firefox
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; for p in scene932 wrap32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-p; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-p
timeout 400 $P cmd /c echo hello > g.txt 2>&1
{ echo "python from $(up)"; timeout 130 python3 -c "
import hashlib
while True: hashlib.sha256(b'x' * 1000000).digest(); sum(i * i for i in range(20000))"; echo "end $(up)"; } > r.txt 2>&1; post r.txt python
{ echo "scene from $(up)"; timeout 150 $P cmd /c "Z:\\tmp\\scene932.exe 130 1400 300 100 > Z:\\tmp\\o.txt" > g.txt 2> e.txt; tr -d '\r' < o.txt | tail -5; echo "end $(up)"; pkill -9 -f scene932; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt scene
{ echo "wrap from $(up)"; timeout 150 $P cmd /c "Z:\\tmp\\wrap32.exe 20 9 > Z:\\tmp\\o.txt" > g.txt 2> e.txt; tr -d '\r' < o.txt | tail -9; echo "end $(up)"; pkill -9 -f wrap32; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt wrap
{ echo "steam from $(up)"; (gtk-launch steam > /dev/null 2>&1 &); sleep 130; echo "end $(up)"; steam -shutdown > /dev/null 2>&1; sleep 15; pkill -9 steamwebhelper; } > r.txt 2>&1; post r.txt steam
{ echo "firefox from $(up)"; (firefox $H/page.html > /dev/null 2>&1 &); sleep 70; echo "end $(up)"; pkill firefox; sleep 3; } > r.txt 2>&1; post r.txt firefox
sudo -n sync; sudo -n poweroff
