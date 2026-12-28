# In the installed Mint, with Proton 10, alone and in the container that Steam and Lutris use: which card Direct3D 8, 9 and 11 get, and do they draw right
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ env | grep "PROTON\|GLIBC\|WINE"; ls -l /dev/shm /run/xbox-vm; for v in GE-Proton10-34; do mkdir -p ~/ge; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; done
  for p in d3d11test d3d11test32 d3d9test d3d9test32 d3d8test d3d8test32 ddtest32; do wget -qO $p.exe $H/win/$p.exe; done; ls -l *.exe
  wget -qO umu.json "https://api.github.com/repos/Open-Wine-Components/umu-launcher/releases/latest"; U=$(grep -o 'https://[^"]*zipapp[^"]*tar' umu.json | head -1); echo "umu: $U"; wget -qO umu.tar "$U" && mkdir -p ~/umu && tar xf umu.tar -C ~/umu; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 UMU_ID=umu-default GAMEID=umu-default PROTONFIXES_DISABLE=1
w() { n=$1; e=$2; end=$3; shift 3; rm -f o.txt; { echo "$n from $(up)"; timeout 90 env "$@" cmd /c "Z:\\tmp\\$e > Z:\\tmp\\o.txt" > g.txt 2> e.txt &
  k=0; while [ $k -lt 70 ] && ! grep -q "$end" o.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; tr -d '\r' < o.txt | grep -v "^OK" | head -40; echo "end $(up)"; pkill -9 -f "${e%% *}"; pkill -9 wineserver; sleep 3; } > r.txt 2>&1; post r.txt "$n"; }
all() { n=$1; shift; w $n-d3d11 "d3d11test.exe 5 100" "D3D11 END" "$@"; w $n-d3d9 d3d9test.exe "D3D9 TEST" "$@"; w $n-d3d9-32 d3d9test32.exe "D3D9 TEST" "$@"; w $n-d3d8 d3d8test.exe "D3D8 END" "$@"; w $n-d3d8-32 d3d8test32.exe "D3D8 END" "$@"; }
export STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; S="$HOME/ge/GE-Proton10-34/proton run"; w steam-old-32 d3d9test32.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $S; w steam-old-64 d3d9test.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $S; w steam-eaw-options ddtest32.exe "TEST" PROTON_USE_WINED3D=1 "WINEDLLOVERRIDES=ddraw=n,b" $S; w steam-old-d3d8 d3d8test32.exe "D3D8 END" PROTON_USE_WINED3D=1 $S
{ ls -l ~/pfx-a/pfx/drive_c/windows/system32/d3d*.dll ~/pfx-a/pfx/drive_c/windows/syswow64/d3d9.dll ~/pfx-a/pfx/drive_c/users/steamuser/AppData/Local/Temp ~/pfx-a/pfx/drive_c/users/steamuser/Temp; } > r.txt 2>&1; post r.txt prefix
unset STEAM_COMPAT_DATA_PATH; export PROTONPATH=$HOME/ge/GE-Proton10-34 WINEPREFIX=$HOME/pfx-umu; R=$(find ~/umu -name umu-run | head -1)
timeout 500 $R cmd /c "dir Z:\\dev\\shm" > r.txt 2>&1; post r.txt container-files
w lutris-old-32 d3d9test32.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $R; w lutris-old-64 d3d9test.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $R; w lutris-old-again d3d9test32.exe "D3D9 TEST" PROTON_USE_WINED3D=1 $R

{ ls -l ~/pfx-umu/drive_c/windows/system32/d3d*.dll ~/pfx-umu/drive_c/windows/syswow64/d3d9.dll; free -m; } > r.txt 2>&1; post r.txt end
sudo -n sync; sudo -n poweroff
