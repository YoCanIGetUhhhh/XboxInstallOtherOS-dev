# In the installed Mint: H.264 right after the start of Firefox, four times.  Does Firefox give up the decoder of the app because pictures come late?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport
for d in ~/.mozilla/firefox/*/ ~/.config/mozilla/firefox/*/; do [ -f "$d/prefs.js" ] && ! grep -q aboutwelcome "$d/user.js" 2>/dev/null && printf 'user_pref("media.autoplay.default", 0);\nuser_pref("browser.aboutwelcome.enabled", false);\nuser_pref("datareporting.policy.dataSubmissionEnabled", false);\n' >> "$d/user.js"; done
k=0
for v in vp9_1080p30.webm h264_1080p30.mp4 h264_1080p30.mp4 h264_1080p30.mp4 h264_1080p30.mp4; do
  k=$((k + 1)); rm -f /tmp/ff.log*
  (MOZ_LOG=FFmpegVideo:4 MOZ_LOG_FILE=/tmp/ff.log firefox "$H/yt.html#$v" > f.txt 2>&1 &)
  { echo "=== $k $v from $(cut -d' ' -f1 /proc/uptime)"; for i in 1 2 3; do sleep 10; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); xprop -id $T WM_NAME 2>/dev/null | cut -d= -f2; done
    cat /tmp/ff.log* 2>/dev/null | grep -i "slow\|SW decode\|error\|fail\|in time" | sed 's/^.*D\/FFmpegVideo//' | cut -c1-180 | sort | uniq -c | sort -rn | head -8; echo "=== end"; } > a.txt 2>&1; post a.txt h264
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4
done
sudo -n poweroff
