# In the installed Mint, after direct2.sh: windows moved, hidden and shown again, two programs at once, the whole screen left and back, a program that is killed, the desktop after it
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ sudo apt-get -qq update; sudo apt-get -qq install -y xdotool wmctrl; which xdotool wmctrl; [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; for p in full9 full932 scene932 d3d9test32; do [ -f $p.exe ] || wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe; ls ~/ge; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
run() { o=$1; shift; timeout 200 $P cmd /c "Z:\\tmp\\$* > Z:\\tmp\\$o" > /dev/null 2>&1 & }
wfor() { k=0; while [ $k -lt $3 ] && ! grep -q "$2" $1 2>/dev/null; do sleep 1; k=$((k+1)); done; }
say() { echo "$(up) $*"; }
rm -f a.txt b.txt; { run a.txt full932.exe 640 480 70 w; wfor a.txt "window:" 60; sleep 8; W=$(xdotool search --name "Direct3D 9" | tail -1); say "window $W: $(xdotool getwindowgeometry $W | tr '\n' ' ')"
  say hide; xdotool windowminimize $W; sleep 9; say show; xdotool windowactivate $W; sleep 9; say move; xdotool windowmove $W 500 250; sleep 9; say larger; xdotool windowsize $W 900 420; sleep 9; say "desktop shown"; wmctrl -k on; sleep 9; say "windows back"; wmctrl -k off; sleep 9; wfor a.txt "FULL END" 40; tr -d '\r' < a.txt; } > r.txt 2>&1; post r.txt window
rm -f a.txt b.txt; { run a.txt full932.exe 480 360 45 w; wfor a.txt "window:" 60; run b.txt scene932.exe 25 1000 100 300; sleep 20; xdotool search --name "Direct3D 9" | tail -1 | xargs -r -I{} xdotool windowmove {} 640 300; say "both"; sleep 16; wfor a.txt "FULL END" 60; wfor b.txt "^END" 60; tr -d '\r' < a.txt; tr -d '\r' < b.txt; } > r.txt 2>&1; post r.txt two-programs
rm -f a.txt b.txt; { run a.txt full932.exe 800 600 60; wfor a.txt "window:" 60; sleep 9; say "leave: $(xrandr | grep '\*')"; xdotool key alt+Tab; sleep 10; say "left: $(xrandr | grep '\*'), active $(xdotool getactivewindow getwindowname)"; W=$(xdotool search --name "Direct3D 9" | tail -1); xdotool windowactivate $W; sleep 10; say "back: $(xrandr | grep '\*'), active $(xdotool getactivewindow getwindowname)"; wfor a.txt "FULL END" 60; tr -d '\r' < a.txt; } > r.txt 2>&1; post r.txt whole-screen-left
rm -f a.txt b.txt; { run a.txt full932.exe 800 600 60; wfor a.txt "window:" 60; sleep 9; say "kill: $(xrandr | grep '\*')"; pkill -9 -f full932.exe; sleep 10; say "killed: $(xrandr | grep '\*')"; tr -d '\r' < a.txt; } > r.txt 2>&1; post r.txt killed
rm -f a.txt; { run a.txt d3d9test32.exe; wfor a.txt "D3D9 TEST" 100; tr -d '\r' < a.txt | grep -v "^OK"; say end; } > r.txt 2>&1; post r.txt after
pkill -9 wineserver; (firefox --new-window $H/film.html > /dev/null 2>&1 &); sleep 45; echo "$(up)" > r.txt; post r.txt browser; pkill firefox; sleep 4
while [ $(cut -d. -f1 /proc/uptime) -lt 930 ]; do sleep 1; done
run a.txt full932.exe 1024 768 100; sleep 25; echo "$(up) restart now" > r.txt; post r.txt restart; sudo -n sync; echo b | sudo -n tee /proc/sysrq-trigger
