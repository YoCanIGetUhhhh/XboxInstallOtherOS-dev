# In the installed Mint: Direct3D 9 straight to the graphics card, with Proton 10 (Steam's way, and in the container that Steam and Lutris use): right, fast, in a window, on the whole screen
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ env | grep "PROTON\|GLIBC\|WINE"; ls -l /dev/shm; mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz
  for p in d3d9test d3d9test32 scene9 scene932 full9 full932 d3d11test; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe
  wget -qO umu.json "https://api.github.com/repos/Open-Wine-Components/umu-launcher/releases/latest"; U=$(grep -o 'https://[^"]*zipapp[^"]*tar' umu.json | head -1); wget -qO umu.tar "$U" && mkdir -p ~/umu && tar xf umu.tar -C ~/umu; } > r.txt 2>&1; post r.txt files
export X3D_LOG=1 WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 UMU_ID=umu-default GAMEID=umu-default PROTONFIXES_DISABLE=1
w() { n=$1; e=$2; end=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 400 env "$@" cmd /c "Z:\\tmp\\$e > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 390 ] && ! grep -q "$end" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt | grep -v "^OK" | head -40; grep -h "x3d:" g.txt e.txt | sort | uniq -c | head; echo "end $(up)"; pkill -9 -f "${e%% *}"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
export STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
w steam-test d3d9test.exe "D3D9 TEST" $P; w steam-test-32 d3d9test32.exe "D3D9 TEST" $P
w steam-window-32 "full932.exe 640 480 25 w" "FULL END" $P; w steam-full-32 "full932.exe 640 480 25" "FULL END" $P; w steam-full-1024 "full9.exe 1024 768 20" "FULL END" $P
w steam-scene-32 "scene932.exe 25 1000 100 300" "^END" $P; w steam-scene-32-opengl "scene932.exe 25 1000 100 300" "^END" XBOX_VM_OPENGL=1 $P
{ ls -l ~/pfx-a/pfx/drive_c/windows/system32/d3d9.dll ~/pfx-a/pfx/drive_c/windows/syswow64/d3d9.dll ~/pfx-a/pfx/drive_c/users/steamuser/Temp ~/pfx-a/pfx/drive_c/users/steamuser/AppData/Local/Temp; } > r.txt 2>&1; post r.txt prefix
unset STEAM_COMPAT_DATA_PATH; export PROTONPATH=$HOME/ge/GE-Proton10-34 WINEPREFIX=$HOME/pfx-umu; R=$(find ~/umu -name umu-run | head -1); timeout 500 $R cmd /c "dir Z:\\dev\\shm" > r.txt 2>&1; post r.txt container-files
w lutris-test-32 d3d9test32.exe "D3D9 TEST" WINEDLLOVERRIDES=winemenubuilder= PROTON_DXVK_D3D8=1 $R; w lutris-full-32 "full932.exe 800 600 20" "FULL END" WINEDLLOVERRIDES=winemenubuilder= $R
w lutris-old-setting d3d9test32.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $R; w lutris-d3d11 "d3d11test.exe 5 100" "D3D11 END" $R
free -m > r.txt; post r.txt end; sudo -n sync; sudo -n poweroff
