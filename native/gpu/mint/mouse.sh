# In the installed Mint: a program that wants the mouse like a game does, with the normal mouse and with one that changes by itself;
# then films in full screen (Firefox and the player of Mint), where the pointer goes away as well.
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
hand() { echo "$1" > a.txt; wget -qO- --post-file=a.txt $H/file/auto.txt > /dev/null; sleep 1; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
{ mkdir -p ~/ge; wget -qO ~/p.tar.gz "$G"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; ls ~/ge; wget -qO mouse32.exe $H/win/mouse32.exe; ls -l mouse32.exe; xinput list 2>/dev/null; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTON_USE_XALIA=0 PROTON_USE_WINED3D=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-m; P="$HOME/ge/GE-Proton10-34/proton run"; mkdir -p ~/pfx-m
timeout 400 $P cmd /c echo hello > g.txt 2>&1
run() { # name, what the mouse does
  hand "$2"; rm -f o.txt; { echo "$1 from $(up)"; timeout 300 $P cmd /c "Z:\\tmp\\mouse32.exe 9 menu own dinput warp raw clip menu > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 200 ] && ! grep -q "MOUSE END" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt; echo "end $(up)"; hand "1 0"; } > r.txt 2>&1; post r.txt "$1"; pkill -9 -f mouse32; pkill -9 wineserver; sleep 3; }
run normal "0 1"
run itself "1 1"
run normal-again "0 1"
run itself-again "1 1"
hand "1 2"
{ echo "film in Firefox from $(up)"; cat > film.html <<'X'
<title>film</title><body style="margin:0;background:#224"><video id=v src="http://10.0.2.2:8000/vp9_1080p30.webm" width=640 loop muted autoplay controls></video>
<script>setTimeout(()=>v.requestFullscreen().catch(e=>{document.title="film "+e}),4000); setInterval(()=>{ if(!document.title.includes("rror")) document.title="film "+v.videoWidth+" "+v.currentTime.toFixed(0)+(document.fullscreenElement?" FULL":"")},1000)</script>
X
mkdir -p ~/ffp; echo 'user_pref("full-screen-api.allow-trusted-requests-only", false); user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false);' > ~/ffp/user.js; (firefox --profile ~/ffp file:///tmp/film.html > /dev/null 2>&1 &); sleep 100; xprop -root _NET_CLIENT_LIST | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME; done; echo "end $(up)"; pkill -f firefox; sleep 4; } > r.txt 2>&1; post r.txt film-firefox
{ echo "film in the player of Mint from $(up)"; wget -qO film.webm $H/vp9_1080p30.webm; ls -l film.webm; which celluloid mpv vlc; (celluloid --mpv-fs=yes --mpv-loop=inf film.webm > /dev/null 2>&1 &); sleep 70; echo "end $(up)"; pkill celluloid; sleep 3; } > r.txt 2>&1; post r.txt film-player
hand "1 1"; sleep 12; hand "1 0"; sleep 2
sudo -n sync; sudo -n poweroff
