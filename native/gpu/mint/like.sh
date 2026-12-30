# In the installed Mint: AV1 films made like YouTube's (pictures that are decoded long before they are shown, film grain, two parts for each picture).  Can they be seen?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("media.autoplay.default", 0);' > ~/ffp/user.js; echo "$PREFS" >> ~/ffp/user.js
for v in ${FILMS:-av1_480p.mp4 av1_black.mp4}; do
  rm -f /tmp/moz*; echo "$v from $(up)" > r.txt; (MOZ_LOG="FFmpegVideo:5,Dmabuf:5,PlatformDecoderModule:4" MOZ_LOG_FILE=/tmp/moz firefox --profile ~/ffp "$H/like.html#$v,${STEP:-14}${LIGHT:+,light}" > /dev/null 2>&1 &)
  for i in ${LOOPS:-1 2 3 4 5}; do sleep 8; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); echo "$(up) $(xprop -id $T WM_NAME 2>/dev/null | cut -c1-120)" >> r.txt; done
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4; post r.txt $v
  cat /tmp/moz* 2>/dev/null | cut -d']' -f2- | sed 's/0x[0-9a-f]*/P/g; s/[0-9a-f]*[0-9][0-9a-f]*/N/g' | sort | uniq -c | sort -rn | head -40 | cut -c1-200 > r.txt; post r.txt log-$v
done
sudo -n sync; sudo -n poweroff
