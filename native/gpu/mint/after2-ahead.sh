# In the installed Mint: Firefox and Steam stay open while a big game runs.  How long does a new tab in Firefox take before and after it, and what do settings of Linux change?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
ms() { date +%s%3N; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate; pkill -f updatedb
SETTING=ahead
[ $SETTING = zswap ] && sudo -n sh -c 'echo Y > /sys/module/zswap/parameters/enabled'
[ $SETTING = ahead ] && sudo -n sh -c 'echo 512 > /sys/block/vda/queue/read_ahead_kb'
[ $SETTING = both ] && sudo -n sh -c 'echo Y > /sys/module/zswap/parameters/enabled; echo 512 > /sys/block/vda/queue/read_ahead_kb'
cat > web.py <<'P'
import http.server, time, sys
class S(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path.startswith('/done'):
            open('/tmp/done.txt', 'a').write('%s %d\n' % (self.path[6:], time.time() * 1000)); b = b'ok'
        else:
            b = ('<title>tab</title><body>' + ''.join('<div style="border:1px solid #%03x">%d %s</div>' % (i % 4096, i, 'text ' * 20) for i in range(1500)) + '<script>requestAnimationFrame(function(){requestAnimationFrame(function(){fetch("/done?%s")})})</script>' % self.path[1:]).encode()
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
http.server.ThreadingHTTPServer(('127.0.0.1', 8123), S).serve_forever()
P
: > done.txt; (python3 web.py > /dev/null 2>&1 &)
{ [ -d ~/ge/GE-Proton10-34 ] || { mkdir -p ~/ge; v=GE-Proton10-34; wget -qO ~/p.tar.gz "https://github.com/GloriousEggroll/proton-ge-custom/releases/download/$v/$v.tar.gz"; tar xf ~/p.tar.gz -C ~/ge && rm ~/p.tar.gz; }; wget -qO load932.exe $H/win/load932.exe; ls -l load932.exe; cat /sys/module/zswap/parameters/enabled /sys/block/vda/queue/read_ahead_kb; } > r.txt 2>&1; post r.txt "setting $SETTING"
export WINEDEBUG=-all STEAM_COMPAT_CLIENT_INSTALL_PATH=$HOME/.local/share/Steam SteamAppId=0 SteamGameId=0 PROTONFIXES_DISABLE=1 PROTON_USE_XALIA=0 STEAM_COMPAT_DATA_PATH=$HOME/pfx-a; mkdir -p ~/pfx-a; P="$HOME/ge/GE-Proton10-34/proton run"
timeout 400 $P cmd /c echo hello > g.txt 2>&1
mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("browser.sessionstore.resume_from_crash", false); user_pref("media.autoplay.default", 0); user_pref("browser.tabs.unloadOnLowMemory", false);' > ~/ffp/user.js
W=http://127.0.0.1:8123
tab() { n=$1; t=$(ms); (firefox --profile ~/ffp $W/$n > /dev/null 2>&1 &); k=0; while [ $k -lt 1200 ] && ! grep -q "^$n " done.txt; do sleep 0.05; k=$((k+1)); done; printf "%s " $(( $(grep "^$n " done.txt | cut -d' ' -f2) - t )); sleep 2; }
vm() { awk '/^(pswpin|pswpout|pgmajfault|workingset_refault_file|workingset_refault_anon|pgsteal_kswapd|pgsteal_direct|zswpin|zswpout) /{printf "%s %s, ", $1, $2}' /proc/vmstat; echo; free -m | sed -n 2,3p; for f in memory io; do echo "$f $(head -1 /proc/pressure/$f)"; done; awk '{print "disk reads", $1, "MB", $3/2048, "ms", $4}' /sys/block/vda/stat; }
{ printf "TABS start: "; tab a0; echo; } > r.txt 2>&1; for i in 1 2 3 4; do (firefox --profile ~/ffp "$H/like.html#av1_480p.mp4,9" > /dev/null 2>&1 &); sleep 5; done
(steam > /tmp/steam.txt 2>&1 &); k=0; while [ $k -lt 120 ]; do sleep 1; k=$((k+1)); xprop -root _NET_CLIENT_LIST | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null; done | grep -q "Sign in to Steam" && break; done; sleep 15
{ printf "TABS before the game: "; for i in 1 2 3 4; do tab b$i; done; echo; vm; } >> r.txt 2>&1; post r.txt before
for g in 1 2; do rm -f o.txt; { echo "game from $(up)"; timeout 400 $P cmd /c "Z:\\tmp\\load932.exe ${GAME:-90 9 300 500 plain} > Z:\\tmp\\o.txt" > g.txt 2>&1; tr -d '\r' < o.txt | tail -14; sudo -n dmesg | grep -i 'out of memory\|oom-kill\|oom_reaper' | tail -3 | cut -c1-200; swapon --show; echo "end $(up)"; vm; printf "TABS after game $g: "; for i in 1 2 3 4; do tab g$g$i; done; echo; vm; free -m; } > r.txt 2>&1; post r.txt "after $g"; done
sudo -n sync; sudo -n poweroff
