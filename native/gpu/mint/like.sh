# In the installed Mint: a page laid out like YouTube's, one part after the other.  When is the film gone?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("media.autoplay.default", 0);' > ~/ffp/user.js
for v in av1_480p.mp4 vp9_480p.webm; do
  rm -f /tmp/moz*; echo "$v from $(up)" > r.txt; (MOZ_LOG="FFmpegVideo:5,Dmabuf:5,PlatformDecoderModule:4" MOZ_LOG_FILE=/tmp/moz firefox --profile ~/ffp "$H/like.html#$v,9" > /dev/null 2>&1 &)
  for i in $(seq 1 14); do sleep 8; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); echo "$(up) $(xprop -id $T WM_NAME 2>/dev/null | cut -c1-120)" >> r.txt; done
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4; post r.txt $v
  cat /tmp/moz* 2>/dev/null | cut -d']' -f2- | sed 's/0x[0-9a-f]*/P/g; s/[0-9][0-9]*/N/g' | sort | uniq -c | sort -rn | head -70 | cut -c1-230 > r.txt; post r.txt log-$v
done
sudo -n sync; sudo -n poweroff
