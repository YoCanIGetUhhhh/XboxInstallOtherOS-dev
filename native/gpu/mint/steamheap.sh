# In the installed Mint: does the Steam client start with another memory library?  On new versions of the C library the client ends
# itself at "Install" with "free(): chunks in smallbin corrupted"; the same message in other programs is gone with tcmalloc.
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ sudo -n apt-get update 2>&1 | tail -1; apt-cache policy libtcmalloc-minimal4t64 | head -3; sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y libtcmalloc-minimal4t64 2>&1 | grep -i "newly\|need to get\|^E:\|error" ; dpkg -L libtcmalloc-minimal4t64 | grep "\.so"; dpkg -l libc6 | tail -1 | awk '{print $2,$3}'
  wget -qO heap $H/heap && chmod +x heap; L=/usr/lib/x86_64-linux-gnu/libtcmalloc_minimal.so.4
  echo "-- as it is:"; ./heap 2>&1; echo "exit $?"; echo "-- with tcmalloc:"; LD_PRELOAD=$L ./heap 2>&1; echo "exit $?"
  echo "-- with a big cache of the C library:"; GLIBC_TUNABLES=glibc.malloc.tcache_count=65535 ./heap 2>&1; echo "exit $?"; } > a.txt 2>&1; post a.txt heap
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
try() { # name, variables
  n=$1; shift; { echo "$n from $(up)"; (env "$@" steam > /tmp/log-$n.txt 2>&1 &); k=0; while [ $k -lt 240 ]; do sleep 1; k=$((k+1)); case "$(wins)" in *"Sign in to Steam"*) echo "SIGN-IN WINDOW after $k s"; break;; esac; done; sleep 20
    for p in $(pgrep -x steam) $(pgrep steamwebhelper | head -3); do echo "$p $(tr '\0' ' ' < /proc/$p/cmdline | cut -c1-90) | tcmalloc: $(grep -c tcmalloc /proc/$p/maps 2>/dev/null) | $(tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep "GLIBC_TUN\|LD_PRELOAD" | tr '\n' ' ' | cut -c1-160)"; done
    wins; echo; ps -eo rss,comm --sort=-rss | sed -n 2,5p | tr '\n' ';'; echo; grep -i "preload\|free()\|abort\|error" /tmp/log-$n.txt | sort | uniq -c | sort -rn | head -8 | cut -c1-200
    steam -shutdown > /dev/null 2>&1; k=0; while pgrep -x steam > /dev/null && [ $k -lt 60 ]; do sleep 1; k=$((k+1)); done; pkill -x steam; sleep 3; echo "end $(up)"; } > r.txt 2>&1; post r.txt $n; }
try normal X=1
try tcmalloc LD_PRELOAD=/usr/lib/x86_64-linux-gnu/libtcmalloc_minimal.so.4
try bigcache GLIBC_TUNABLES=glibc.malloc.tcache_count=65535
# Valve's small text client, as far as it goes without an account: it loads itself, shows its prompt and ends
{ mkdir -p ~/steamcmd; cd ~/steamcmd; a=$(up); [ -f steamcmd.sh ] || wget -qO- https://steamcdn-a.akamaihd.net/client/installer/steamcmd_linux.tar.gz | tar xz; timeout 300 ./steamcmd.sh +quit 2>&1 | tail -12 | cut -c1-200; echo "steamcmd: from $a to $(up)"; } > /tmp/k.txt 2>&1; cd /tmp; post k.txt steamcmd
sudo -n sync; sudo -n poweroff
