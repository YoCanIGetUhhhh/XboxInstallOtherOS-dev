# In the installed Mint: how fast is the desktop after a big game?  The same things are opened before and after it (his words: "after playing Oblivion the whole OS comes to a halt almost")
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
ms() { date +%s%3N; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; wget -qO load932.exe $H/win/load932.exe; ls -l load932.exe; swapon --show; cat /proc/sys/vm/swappiness /proc/sys/vm/page-cluster; cat /sys/module/zswap/parameters/enabled; for f in xed thunar gnome-calculator xfce4-appfinder firefox; do command -v $f; done; } > r.txt 2>&1; post r.txt files
mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("browser.sessionstore.resume_from_crash", false); user_pref("media.autoplay.default", 0);' > ~/ffp/user.js
xprop -spy -root _NET_CLIENT_LIST 2>/dev/null | while read -r l; do echo "$(ms) $(echo "$l" | tr -cd ',' | wc -c)"; done > wins.txt &
sleep 2
one() { # name, program to end, command: ms until there is one window more
  n=$1; e=$2; shift 2; a=$(tail -1 wins.txt | cut -d' ' -f2); t=$(ms); ("$@" > /dev/null 2>&1 &); k=0
  while [ $k -lt 600 ]; do b=$(tail -1 wins.txt | cut -d' ' -f2); [ "$b" -gt "$a" ] && break; sleep 0.1; k=$((k+1)); done
  w=$(awk -v t=$t -v a=$a '$1 >= t && $2 > a {print $1; exit}' wins.txt); printf "%s %s, " "$n" "$(( ${w:-$(ms)} - t ))"; sleep 2; case $e in thunar) thunar -q;; firefox) pkill -x firefox-bin; pkill -x firefox;; *) pkill -f $e;; esac; k=0; while [ "$(tail -1 wins.txt | cut -d' ' -f2)" -gt "$a" ] && [ $k -lt 50 ]; do sleep 0.1; k=$((k+1)); done; sleep 1; }
vm() { awk '/^(pswpin|pswpout|pgmajfault|workingset_refault_file|workingset_refault_anon|pgsteal_kswapd|allocstall_normal|allocstall_movable) /{printf "%s %s, ", $1, $2}' /proc/vmstat; echo; free -m | sed -n 2,3p; for f in cpu memory io; do echo "$f $(head -1 /proc/pressure/$f)"; done; }
round() { { echo "== $1 at $(up)"; vm; printf "TIMES $1: "; one files thunar thunar /usr; one editor xed xed; one calculator gnome-calculator gnome-calculator; one finder xfce4-appfinder xfce4-appfinder; one firefox firefox firefox --profile $HOME/ffp $H/like.html#av1_480p.mp4,9; echo; vm; echo "end $(up)"; } > r.txt 2>&1; post r.txt "$1"; }
round first; round second
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 PROTON_USE_XALIA=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
timeout 400 $P cmd /c echo hello > g.txt 2>&1
(firefox --profile ~/ffp "$H/like.html#av1_480p.mp4,9" > /dev/null 2>&1 &); sleep 45; pkill -x firefox-bin; pkill -x firefox; sleep 3
(steam > /tmp/steam.txt 2>&1 &); k=0; while [ $k -lt 120 ]; do sleep 1; k=$((k+1)); xprop -root _NET_CLIENT_LIST | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null; done | grep -q "Sign in to Steam" && break; done; sleep 10
round steam
rm -f o.txt; { echo "game from $(up)"; vm; timeout 400 $P cmd /c "Z:\\tmp\\load932.exe ${GAME:-200 8 400 700 plain} > Z:\\tmp\\o.txt" > g.txt 2>&1; tr -d '\r' < o.txt | tail -4; echo "end $(up)"; vm; } > r.txt 2>&1; post r.txt game
round after1; round after2; sleep 40; round after3
sudo -n sync; sudo -n poweroff
