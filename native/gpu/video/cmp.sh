# How good is this Linux on the engine?  The same measurements for Debian and Mint.  Read by xff.sh (say, up, arg).  Results of the pages come with POST to serve.py.
FF=$(command -v firefox-esr || command -v firefox); H=http://10.0.2.2:8000; ms() { date +%s%3N; }
# prof=1: for prof_report.py: what is done from now on, the functions of Linux, the libraries of the processes of Firefox
P=$(arg prof); mark() { [ -z "$P" ] || curl -s -X POST -d x "$H/mark/$(echo "$*" | tr ' ' '_')" > /dev/null; }
maps() { [ -z "$P" ] || for p in $(pgrep "$1"); do { cat /proc/$p/task/*/comm | sort -u | tr '\n' ',' | sed 's/^/# /'; echo; grep ' r.xp ' /proc/$p/maps; } | curl -s -X POST --data-binary @- "$H/file/maps-$p" > /dev/null; done; }
# how much was read from the disk, and what became of the pages in memory
vm() { awk -v w="$*" '/^(pgpgin|pgpgout|pgfault|pgmajfault|workingset_refault_file|workingset_refault_anon|pgsteal_kswapd|pgsteal_direct|pgscan_file|thp_fault_alloc|pgfree|numa_hit) /{s=s $1 " " $2 ", "} END{print "XFF VM " w ": " s}' /proc/vmstat; }
mark start; [ -z "$P" ] || sudo -n grep -i ' [tw] ' /proc/kallsyms | curl -s -X POST --data-binary @- $H/file/kallsyms > /dev/null
. /etc/os-release; say "SYSTEM $PRETTY_NAME, kernel $(uname -r), $(dpkg-query -W -f '${Package} ${Version}, ' firefox-esr firefox libgl1-mesa-dri xfwm4 2>/dev/null)"
grep -H . /sys/devices/system/cpu/vulnerabilities/* | sed 's/.*vulnerabilities.//' | grep -v 'Not affected' | tr '\n' ';' | sed 's/^/XFF protections: /'; echo; cat /sys/kernel/debug/sched/preempt 2>/dev/null; sudo -n sh -c 'cat /sys/kernel/debug/sched/preempt' | sed 's/^/XFF preemption: /'; sed 's/^/XFF clock: /' /sys/devices/system/clocksource/clocksource0/current_clocksource
systemd-analyze 2>/dev/null | head -1 | sed 's/^/XFF boot: /'; systemd-analyze blame 2>/dev/null | head -8 | tr '\n' ';' | tr -s ' ' | sed 's/^/XFF boot, the longest: /'; echo
for n in lightdm Xorg xfce4-session xfwm4 xfsettingsd xfce4-panel xfdesktop; do p=$(pidof -s $n); [ -n "$p" ] && printf '%s %s, ' $n $(awk '{print $22/100}' /proc/$p/stat); done | sed 's/^/XFF started at: /'; echo
# CPU time of everything for $1 seconds
cpu() { head -1 /proc/stat; grep "^intr\|^ctxt" /proc/stat | cut -d' ' -f1,2; cat /proc/[0-9]*/stat 2>/dev/null | sed 's/^\([0-9]*\) (\(.*\)) \(.*\)$/\1 \3 \2/' | awk '{n=""; for(i=52;i<=NF;i++) n=n"_"$i; print "p", $1 n, $13+$14}'; }
busy() { cpu > /tmp/c1; sleep $1; cpu > /tmp/c2; awk -v s=$1 -v w="$2" 'FNR==1{f++} $1=="cpu"{if(f==1)for(i=2;i<9;i++)c[i]=$i; else printf "XFF CPU, %s: programs %.0f%%, Linux %.0f%%, interrupts %.1f%%, idle %.0f%% of 300%%", w, ($2+$3-c[2]-c[3])/s, ($4-c[4])/s, ($7+$8-c[7]-c[8])/s, ($5+$6-c[5]-c[6])/s}
  $1=="intr"||$1=="ctxt"{if(f==1)x[$1]=$2; else printf ", %s %d/s", $1, ($2-x[$1])/s}  $1=="p"{if(f==1)t[$2]=$3; else {d=$3-t[$2]; if(d>=s*0.3)top[$2]=d/s}} END{print ""; for(k in top)printf "XFF  %5.1f%% %s\n", top[k], k | "sort -k2 -rn"}' /tmp/c1 /tmp/c2 | head -${3:-16}; }
mark -; sleep 20; say "memory after the start: $(free -m | awk '/Mem/{print "used " $3 " MB, free " $4 ", cache " $6}'), $(ls -d /proc/[0-9]* | wc -l) processes and threads of the kernel"
mark nothing to do; busy 20 "nothing to do"; mark -
app() { a=$(ms); "$2" $3 > /dev/null 2>&1 & Q=$!; timeout 20 xdotool search --sync --onlyvisible --class "$1" > /dev/null 2>&1; say "app $2 window after $(($(ms) - a)) ms"; sleep 2; xdotool search --onlyvisible --class "$1" windowclose 2>/dev/null; kill $Q 2>/dev/null; sleep 1; }
# what the operations of Linux cost (micro/kbench.c)
[ -z "$(arg kb)" ] || { curl -s -o /tmp/kbench $H/kbench; chmod +x /tmp/kbench; mark kbench; /tmp/kbench $(arg kb) | sed 's/^/XFF /'; mark -; }
app Xfce4-terminal xfce4-terminal --disable-server; app Xfce4-terminal xfce4-terminal --disable-server; app Thunar thunar /usr/bin; app Thunar thunar /usr/bin
mkdir -p /tmp/p; cp /opt/xff/user.js /tmp/p/; printf 'user_pref("toolkit.startup.max_resumed_crashes", -1);\nuser_pref("browser.sessionstore.resume_from_crash", false);\nuser_pref("full-screen-api.allow-trusted-requests-only", false);\n' >> /tmp/p/user.js
# mozlog=1: why a film stopped, in the words of Firefox
ml() { [ -z "$(arg mozlog)" ] || { ls -la /tmp/moz* | awk '{print $5, $9}' | tr '\n' ',' | sed 's/^/XFF moz /'; echo; for f in /tmp/moz*; do grep -ai "error\|fail\|reject\|0x80\|crash\|timeout\|timed out" $f | grep -vi "0 error" | tail -14 | cut -c1-300 | sed "s,^,XFF moz ${f##*/}: ,"; done; rm -f /tmp/moz*; }; }
[ -z "$(arg mozlog)" ] || export MOZ_LOG="timestamp,PlatformDecoderModule:4,MediaFormatReader:4,RemoteDecoder:4,RemoteMediaManager:4,PDMFactory:4,GMP:4" MOZ_LOG_FILE=/tmp/moz.log
web() { vm before $1; mark $1 start; a=$(ms); $FF --no-remote --profile /tmp/p "$H/bench.html?n=$1&t=$a#$2" > /tmp/ff.log 2>&1 & Q=$!; (while [ -z "$(xdotool search --onlyvisible --class firefox 2>/dev/null)" ]; do sleep 0.1; done; say "$1: window after $(($(ms) - a)) ms")
  sleep 8; mark $1 film; busy 9 "$1, film in a window" 9; mark -; maps "firefox|Web_Co|Web Co|WebExt|Privileged|RDD|Socket Pro|Utility"; mark $1 rest; for i in $(seq 120); do sleep 1; xdotool search --name "bench done" > /dev/null 2>&1 && break; done; say "$1: $(free -m | awk '/Mem/{print "memory used " $3 " MB"}')"; vm $1; [ -n "$(pidof xfwm4)" ] || say "NO WINDOW MANAGER"
  mark $1 close; a=$(ms); kill -TERM $Q; wait $Q 2>/dev/null; mark -; say "$1: closed after $(($(ms) - a)) ms"; ml; sleep 3; }
W=$(arg web); for x in $(echo ${W:-first:vp9_1080p30.webm,second:h264_1080p30.mp4,third:av1_1080p30.mp4,fourth:vp9_tone_1080p30.webm} | tr ',' ' '); do web ${x%%:*} ${x#*:}; done
if [ "$(arg wine)" != 0 ] && command -v wine > /dev/null; then
  export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all; cd /tmp
  for i in 1 2 3; do mark wine start $i; a=$(ms); timeout 120 wine cmd /c exit > /dev/null 2>&1; say "wine start $i: $(($(ms) - a)) ms"; vm wine $i; mark -; [ $i = 2 ] && wineserver -k 2>/dev/null; done
  for x in "scene932 12 1000 100 300" "scene9 12 1000 100 300" gltest32 d3d9test32 ddtest32; do set -- $x; curl -s -o $1.exe $H/win/$1.exe; mark $1; timeout 100 wine /tmp/$1.exe $2 $3 $4 $5 > g.txt 2> g.err; R=$?; [ -s g.txt ] || say "$1: nothing, exit $R: $(head -c 300 g.err | tr '\n' '|'), $(ls -d /usr/lib/*/wine/x86_64-windows /usr/lib/wine/x86_64-windows 2>/dev/null | tr '\n' ' ')"; mark -; say "$1: $(grep -a "per picture\|TEST\|speed" g.txt | tail -2 | tr -d '\r' | tr '\n' ' ')"; [ $1 = ddtest32 ] && grep -a "pictures/s" g.txt | tr -d '\r' | sed 's/^/XFF   /'; done
  wineserver -k 2>/dev/null
fi
sudo -n dmesg 2>/dev/null | grep -i "error\|hung\|segfault\|oom\|stall" | tail -6 | sed 's/^/XFF /'
say "END, power off"; sudo -n systemctl poweroff; sleep 100
