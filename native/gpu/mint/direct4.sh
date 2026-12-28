# In the installed Mint: the real Lutris, nothing set: a game with a small start window that starts the game and ends. Then the same without Lutris (umu) and in Steam's way
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=$HOME/old; mkdir -p $G; { for p in launch932 full932 d3d9test32 scene932; do wget -qO $G/$p.exe $H/win/$p.exe; done; ls -l $G; dpkg-query -W lutris; ls -l /dev/shm; } > r.txt 2>&1; post r.txt files
cat > add.py <<'PY'
import sys; sys.path.insert(0, '/usr/lib/python3/dist-packages')
from lutris.startup import init_dirs
from lutris.database.schema import syncdb
from lutris.config import write_game_config
from lutris.database.games import add_or_update
init_dirs(); syncdb(); G = '/home/test/old'
for slug, exe, args in (('old-game', 'launch932.exe', 'full932.exe 800 600 25'), ('old-checks', 'launch932.exe', 'd3d9test32.exe')):
    c = write_game_config(slug, {'game': {'exe': G + '/' + exe, 'args': args, 'prefix': '/home/test/Games/' + slug, 'working_dir': G}, 'system': {}, 'wine': {}})
    print(slug, add_or_update(name=slug, slug=slug, runner='wine', installed=1, installer_slug=slug, configpath=c, directory=G))
PY
python3 add.py > r.txt 2>&1; post r.txt lutris-entry
l() { rm -f $G/launch.txt $G/launch0.txt; { echo "$1 from $(up)"; (timeout $3 lutris -d lutris:rungame/$1 > lut.txt 2>&1 &); k=0; while [ $k -lt $3 ] && ! grep -q "$2" $G/launch.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; echo "end $(up)"; cat $G/launch0.txt $G/launch.txt | tr -d '\r' | grep -v "^OK"
  grep -i "proton\|umu\|exit\|error\|Killing\|quit" lut.txt | cut -c1-220 | tail -25; sleep 6; pkill -f bin/lutris; sleep 4; pkill -9 wineserver; } > r.txt 2>&1; post r.txt lutris-$1; }
l old-game "FULL END" 1300; l old-checks "D3D9 TEST" 400
{ ls ~/.local/share/Steam/compatibilitytools.d ~/.local/share/umu ~/.local/share/lutris/runners/proton 2>&1; find ~/Games -name "d3d9.dll" | xargs ls -l; } > r.txt 2>&1; post r.txt which-proton
U=$(find ~/.local/share/lutris -name umu-run | head -1); cd $G; rm -f launch.txt launch0.txt; { echo "from $(up), $U"; (WINEPREFIX=$HOME/pfx-l GAMEID=umu-default PROTONPATH=GE-Proton timeout 300 python3 $U launch932.exe full932.exe 1024 768 20 > /tmp/u.txt 2>&1; echo "umu ended at $(up)" >> /tmp/u.txt) & k=0; while [ $k -lt 200 ] && ! grep -q "FULL END" launch.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; echo "end $(up)"; cat launch0.txt launch.txt | tr -d '\r'; sleep 8; tail -5 /tmp/u.txt | cut -c1-200; } > /tmp/r.txt 2>&1; cd /tmp; post r.txt umu
free -m > r.txt; df -h / >> r.txt; post r.txt end; sudo -n sync; sudo -n poweroff
