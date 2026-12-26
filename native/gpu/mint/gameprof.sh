# In the installed Mint: which code runs while a game is unpacked and checked, and while Proton makes its first start (needs an engine with prof.py)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
mark() { wget -qO- --post-data=x "$H/mark/$1" > /dev/null; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
echo 0 | sudo -n tee /proc/sys/kernel/randomize_va_space > /dev/null
sudo -n grep -i ' [tw] ' /proc/kallsyms > k.txt; post k.txt file/kallsyms
cd ~; mkdir -p ge t; G=https://github.com/GloriousEggroll/proton-ge-custom/releases/download/GE-Proton10-34/GE-Proton10-34.tar.gz
t() { n=$1; shift; mark "$n"; a=$(up); "$@" > /tmp/o.txt 2>&1; echo "$n: $(echo "$(up) $a" | awk '{printf "%.1f", $1-$2}') s, exit $?"; }
{ mark "-download"; a=$(up); wget -qO p.tar.gz "$G"; ls -l p.tar.gz; echo "download $(echo "$(up) $a" | awk '{printf "%.1f", $1-$2}') s"
  t check sha1sum p.tar.gz; t unpack tar xf p.tar.gz -C ge; mark "-pack"; (cd ge && tar cf - */files/lib/wine/i386-windows | head -c 300000000 | xz -1 -T3 > ~/p.xz); ls -l p.xz
  t lzma sh -c 'xz -dc p.xz > t/a.tar'; t files sh -c 'cp -r ge/* t/; sync'; t remove rm -rf t; } > /tmp/r.txt 2>&1; post /tmp/r.txt files
cd /tmp; for p in d3d9test32 ddtest32 scene932; do wget -qO $p.exe $H/win/$p.exe; done
export PROTON_USE_WINED3D=1 WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx GLIBC_TUNABLES=glibc.malloc.tcache_count=65535; mkdir -p $STEAM_COMPAT_DATA_PATH; P="$HOME/ge/GE-Proton10-34/proton run"
w() { n=$1; p=$2; mark "$n"; a=$(up); rm -f o.txt; timeout 300 $P cmd /c "Z:\\tmp\\$p > Z:\\tmp\\o.txt" > g.txt 2>&1; k=0; while [ $k -lt 240 ] && ! grep -q "TEST PASS\|TEST FAIL\|END \|right, " o.txt 2>/dev/null; do sleep 0.5; k=$((k+1)); done; echo "$n: $(echo "$(up) $a" | awk '{printf "%.1f", $1-$2}') s; $(tr -d '\r' < o.txt | tail -1)"; }
{ t firststart timeout 400 $P cmd /c echo hello; cat o.txt; t secondstart timeout 400 $P cmd /c echo hello; w d3d9 d3d9test32.exe; w ddraw ddtest32.exe; w scene "scene932.exe 30 300 300 100"; w scene2 "scene932.exe 30 300 300 100"; mark "-end"; } > r.txt 2>&1; post r.txt proton
sudo -n sync; sudo -n poweroff
