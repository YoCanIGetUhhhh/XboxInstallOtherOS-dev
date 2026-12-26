# In the installed Mint: the old 32-bit client of Steam was started once with STEAM_FORCE_CLIENT=ubuntu12_32.  What does the normal
# start do afterwards, and what repairs it?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
if ! command -v steam > /dev/null; then { sudo -n dpkg --add-architecture i386; sudo -n apt-get update 2>&1 | tail -1; apt-cache policy steam steam-installer steam-launcher | head -16
  echo 'steam steam/question select I AGREE' | sudo -n debconf-set-selections; echo 'steam steam/license note ' | sudo -n debconf-set-selections; echo 'steam-installer steam/question select I AGREE' | sudo -n debconf-set-selections
  sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y steam-installer steam-libs-amd64 steam-libs-i386:i386 2>&1 | grep -i "^E:\|error\|newly inst\|need to get" ; } > i.txt 2>&1; post i.txt install; fi
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
R=$(ls -d ~/.steam/debian-installation ~/.local/share/Steam 2>/dev/null | head -1)
{ command -v steam; dpkg -S $(command -v steam); file $(command -v steam); echo "folder: $R"; } > r.txt 2>&1; post r.txt which
stop() { timeout 40 steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 40 ]; do sleep 1; k=$((k+1)); done; pkill -9 -x steam; pkill -9 steamwebhelper; sleep 4; }
one() { # name, seconds, then the command
  n=$1; m=$2; shift 2; a=$(up); (env "$@" > /tmp/log-$n.txt 2>&1 < /dev/null &); k=0; w="NO SIGN-IN WINDOW"
  while [ $k -lt $m ]; do sleep 1; k=$((k+1)); case "$(wins)" in *"Sign in to Steam"*) w="SIGN-IN WINDOW"; break;; esac; done
  R=$(ls -d ~/.steam/debian-installation ~/.local/share/Steam 2>/dev/null | head -1)
  { echo "$n: $* -> $w after $k s; windows: $(wins)"; sleep 5; for p in $(pgrep -x steam); do echo "  client: $(readlink /proc/$p/exe)"; done; echo "  window part started $(grep -c 'Starting steamwebhelper with' /tmp/log-$n.txt) times, unknown calls: $(grep -c 'Unknown IPC' /tmp/log-$n.txt)"
    ls -la $R/package | awk '{print $5,$6,$7,$8,$9}' | grep -i "manifest\|installed\|beta" | tr '\n' ';'; echo; ls -la $R/ubuntu12_32/steam $R/steamrt64/steam $R/ubuntu12_64/steam 2>/dev/null | awk '{print $5,$6,$7,$8,$9}'; grep -v "minidump\|Uploading\|response:\|assert_\|^exec \|Unknown IPC" /tmp/log-$n.txt | head -30 | cut -c1-190; } > r.txt 2>&1; post r.txt $n; stop; }
one normal 1000 steam
D=$(ls -d ~/.steam/debian-installation ~/.local/share/Steam 2>/dev/null | head -1)
{ grep -n "FORCE_CLIENT\|steamrt64\|reset\|CLIENT_\|detect_bootstrap" $D/steam.sh | cut -c1-200 | head -60; ls $D; } > r.txt 2>&1; post r.txt starter
one old32 700 STEAM_FORCE_CLIENT=ubuntu12_32 steam -cef-disable-gpu
one after 100 GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam
{ ls $D; ls $D/config $D/package; cat ~/.steam/registry.vdf | head -60; } > r.txt 2>&1; post r.txt before-repair
# repair 1: only the start script is thrown away, the package of the distribution then fetches the client again
{ (timeout 60 steam --reset < /dev/null 2>&1 | tail -4); rm $D/steam.sh; ls $D; } > r.txt 2>&1; post r.txt repair1
one repaired 900 GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam
one second 100 GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam
# repair 2: a new folder
{ mv $D ~/steam-old; ls -la ~/.steam; } > r.txt 2>&1; post r.txt repair2
one newfolder 900 GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam
one third 100 GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 steam
sudo -n sync; sudo -n poweroff
