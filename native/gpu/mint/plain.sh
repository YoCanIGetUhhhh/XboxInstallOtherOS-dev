# In the installed Mint: the Wine of the distribution (not Proton): which file does it open for Direct3D 9, and how
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ which wine wine64; wine --version; dpkg-query -W 'wine*' 'libwine*' 2>/dev/null | grep -v "	$"; ls -l /dev/shm; } > r.txt 2>&1; post r.txt which
{ which wine || { sudo dpkg --add-architecture i386; sudo apt-get -qq update; sudo apt-get -qq install -y wine wine32:i386 > /dev/null; }; sudo apt-get -qq install -y strace > /dev/null; wine --version; find / -name "d3d9.dll" -not -path "/proc/*" 2>/dev/null | head -20; for p in full932 d3d9test32 full9; do wget -qO $p.exe $H/win/$p.exe; done; } > r.txt 2>&1; post r.txt files
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="; wineboot > /dev/null 2>&1; wineserver -k; sleep 2
{ timeout 100 strace -f -s 200 -e trace=open,openat,openat2 -o tr.txt wine full932.exe 640 480 6 w; grep "d3d9" tr.txt | head -30; echo; grep -c . tr.txt; } > r.txt 2>&1; post r.txt trace32
wineserver -k; sleep 2; { timeout 100 wine full932.exe 640 480 6 w; timeout 100 wine full9.exe 640 480 6 w; } > r.txt 2>&1; post r.txt plain
sudo -n sync; sudo -n poweroff
