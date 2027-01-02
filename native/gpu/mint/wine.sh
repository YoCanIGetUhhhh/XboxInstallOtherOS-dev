# In the installed Mint: Wine and Lutris from Mint's own packages (the first part of games.sh of 25 December)
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null
{ echo "start $(up)"; dpkg --print-foreign-architectures; sudo -n dpkg --add-architecture i386; sudo -n apt-get update 2>&1 | tail -2; echo "lists $(up)"
  sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y lutris wine wine32:i386 2>&1 | grep -i "newly installed\|need to get\|disk space\|additional\|fetched\|error\|unable\|^E:\|held\|unmet" | cut -c1-250
  echo "installed $(up)"; wine --version; lutris --version 2>&1 | tail -1; ls -l /dev/ntsync 2>&1; df -h / | tail -1; dpkg -l | grep "^ii.*\(libva2\|va-drivers\|firefox \|mesa-libgallium\|ntsync\)" | awk '{print $2,$3}'; } > a.txt 2>&1; post a.txt apt
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all
a=$(up); wineboot -i > /dev/null 2>&1; echo "first start of Wine: $a to $(up)" > w.txt; post w.txt wineboot
python3 -c "import lutris; print('lutris module there', lutris.__version__)" > l.txt 2>&1; dpkg-query -W lutris wine wine32:i386 >> l.txt 2>&1; post l.txt lutris
wineserver -k 2>/dev/null; sleep 3; sudo -n sync; sudo -n poweroff
