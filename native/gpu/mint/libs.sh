# In the installed Mint: the real Lutris, nothing set: a small start window that starts a program which needs d3dx9_27, dinput8, dsound, xinput1_3 (like games of 2006), then the program alone
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
G=$HOME/old; mkdir -p $G; { for p in launch932 libs932; do wget -qO $G/$p.exe $H/win/$p.exe; done; ls -l $G; dpkg-query -W lutris; } > r.txt 2>&1; post r.txt files
cat > add.py <<'PY'
import sys; sys.path.insert(0, '/usr/lib/python3/dist-packages')
from lutris.startup import init_dirs
from lutris.database.schema import syncdb
from lutris.config import write_game_config
from lutris.database.games import add_or_update
init_dirs(); syncdb(); G = '/home/test/old'
for slug, exe, args in (('old-game', 'launch932.exe', 'libs932.exe'), ('old-alone', 'libs932.exe', '')):
    c = write_game_config(slug, {'game': {'exe': G + '/' + exe, 'args': args, 'prefix': '/home/test/Games/old', 'working_dir': G}, 'system': {}, 'wine': {}})
    print(slug, add_or_update(name=slug, slug=slug, runner='wine', installed=1, installer_slug=slug, configpath=c, directory=G))
PY
python3 add.py > r.txt 2>&1; post r.txt lutris-entry
look() { ls -la ~/.local/share/lutris/runtime ~/.local/share/lutris/runtime/d3d_extras 2>&1 | head -40; find ~/.local/share/lutris/runtime/d3d_extras -name "d3dx9_27*" 2>&1 | xargs -r ls -l; ls -la ~/Games/old/drive_c/windows/syswow64/d3dx9_27* ~/Games/old/drive_c/windows/system32/d3dx9_27* ~/Games/old/drive_c/windows/syswow64/xinput1_3* ~/Games/old/pfx 2>&1 | head -20; }
l() { rm -f $G/launch.txt $G/launch0.txt; { echo "$1 from $(up)"; (timeout $3 lutris -d lutris:rungame/$1 > lut.txt 2>&1 &); k=0; while [ $k -lt $3 ] && ! grep -q "$2" $G/launch.txt lut.txt 2>/dev/null; do sleep 1; k=$((k+1)); done; echo "end $(up)"; cat $G/launch0.txt $G/launch.txt | tr -d '\r'
  grep -i "libs:\|overrides\|proton\|umu\|exit\|error\|Killing\|quit\|extras" lut.txt | cut -c1-420 | tail -40; look; sleep 6; pkill -f bin/lutris; sleep 4; pkill -9 wineserver; } > r.txt 2>&1; post r.txt lutris-$4; }
l old-game "LIBS END\|has exited\|Exit with" 900 first; l old-game "LIBS END\|has exited\|Exit with" 200 second; l old-alone "LIBS END\|has exited\|Exit with" 200 alone
sudo -n sync; sudo -n poweroff
