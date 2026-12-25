# In the installed Mint: H.264 in Firefox, twice alone, then twice while three programs use all CPUs for 8 seconds.  Does the video go on?
# $1 = codecs: installs Mint's package for videos first
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport
W="alone alone load load"
if [ "$1" = codecs ]; then W="load load load"; { echo "=== codecs from $(cut -d' ' -f1 /proc/uptime)"; sudo -n apt-get update 2>&1 | tail -1; sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y mint-meta-codecs 2>&1 | tail -2; echo "installed at $(cut -d' ' -f1 /proc/uptime): $(dpkg -l | grep -c 'libavcodec.*ii\|^ii.*libavcodec')"; } > a.txt 2>&1; post a.txt h264; fi
for d in ~/.mozilla/firefox/*/ ~/.config/mozilla/firefox/*/; do [ -f "$d/prefs.js" ] && ! grep -q max_resumed "$d/user.js" 2>/dev/null && printf 'user_pref("toolkit.startup.max_resumed_crashes", -1);\nuser_pref("browser.sessionstore.resume_from_crash", false);\nuser_pref("media.autoplay.default", 0);\nuser_pref("browser.aboutwelcome.enabled", false);\nuser_pref("datareporting.policy.dataSubmissionEnabled", false);\n' >> "$d/user.js"; done
k=0; v=h264_1080p30.mp4
for w in $W; do
  k=$((k + 1)); rm -f /tmp/ff.log*
  (MOZ_LOG=FFmpegVideo:4 MOZ_LOG_FILE=/tmp/ff.log firefox "$H/yt.html#$v" > f.txt 2>&1 &)
  { echo "=== $k $v $w from $(cut -d' ' -f1 /proc/uptime)"
    for i in $(seq 40); do sleep 0.5; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); xprop -id $T WM_NAME 2>/dev/null | grep -q "shown" && break; done
    [ $w = load ] && for n in 1 2 3; do (timeout 8 sh -c 'while :; do :; done' &); done
    for i in 1 2 3; do sleep 8; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); xprop -id $T WM_NAME 2>/dev/null | cut -d= -f2; done
    cat /tmp/ff.log* 2>/dev/null | grep -i "slow\|SW decode\|error\|fail\|in time" | sed 's/^.*D\/FFmpegVideo//' | cut -c1-180 | tail -4; echo "=== end"; } > a.txt 2>&1; post a.txt h264
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4
done
sudo -n poweroff
