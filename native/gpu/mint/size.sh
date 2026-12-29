# In the installed Mint: films with the size that YouTube calls 480p (854 x 480, an odd number of colour dots), in the page and in full screen.  Can they be seen?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ firefox --version; dpkg -l | grep -E "libgl1-mesa-dri|mesa-va-drivers|libva2 " | awk '{print $2, $3}'; uname -r; } > r.txt 2>&1; post r.txt versions
mkdir -p ~/ffp; echo 'user_pref("full-screen-api.allow-trusted-requests-only", false); user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("media.autoplay.default", 0);' > ~/ffp/user.js
for v in av1_480p.mp4 vp9_480p.webm h264_480p.mp4 av1_1080p30.mp4; do
  echo "$v from $(up)" > r.txt; (firefox --profile ~/ffp "$H/yt.html#$v,full" > /dev/null 2>&1 &)
  for i in 1 2 3 4 5 6; do sleep 8; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); echo "$(up) $(xprop -id $T WM_NAME 2>/dev/null | cut -c1-200)" >> r.txt; done
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4; post r.txt $v
done
sudo -n sync; sudo -n poweroff
