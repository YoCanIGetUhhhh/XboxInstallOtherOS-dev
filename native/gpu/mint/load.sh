# In the installed Mint, with Proton: a program that needs memory and draws like a big game, twice; what stays in use after it, and whether a film in Firefox can be seen then
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; wget -qO load932.exe $H/win/load932.exe; ls -l *.exe; ls ~/ge; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 PROTON_USE_XALIA=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
timeout 400 $P cmd /c echo hello > g.txt 2>&1
wfor() { k=0; while [ $k -lt $3 ] && ! grep -q "$2" $1 2>/dev/null; do sleep 1; k=$((k+1)); done; }
run() { n=$1; shift; rm -f o.txt; { echo "$n from $(up)"; free -m | sed -n 2p; timeout 200 $P cmd /c "Z:\\tmp\\load932.exe $* > Z:\\tmp\\o.txt" > g.txt 2>&1; tr -d '\r' < o.txt; echo "end $(up)"; free -m | sed -n 2p; sleep 20; free -m | sed -n 2p; } > r.txt 2>&1; post r.txt $n; }
run light 25 8 60 20
run layouts 40 8 400 60 layouts
run much 60 8 150 900 plain
run again 40 8 150 700 plain quit
sleep 30
mkdir -p ~/ffp; echo 'user_pref("full-screen-api.allow-trusted-requests-only", false); user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false);' > ~/ffp/user.js
(firefox --profile ~/ffp $H/film.html > /dev/null 2>&1 &); sleep 75; free -m > r.txt; post r.txt firefox
sudo -n sync; sudo -n poweroff
