# In the installed Mint: a page laid out like YouTube's.  Firefox copies each picture of the film (0) or uses it directly (1): is it seen in both cases?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
strings -n 1200 /usr/lib/firefox/libxul.so 2>/dev/null | head -c 10 > /dev/null
python3 - > shaders.txt <<'P'
import re
d=open('/usr/lib/firefox/libxul.so','rb').read()
seen=set()
for m in re.finditer(rb'[\x09\x0a\x0d\x20-\x7e]{1500,}',d):
    t=m.group().decode('latin1')
    if 'vYcbcrBias' in t or 'vRgbFromDebiasedYcbcr' in t:
        for p in re.split(r'(?=#version )',t):
            if ('vYcbcrBias' in p or 'vRgbFromDebiasedYcbcr' in p) and p not in seen:
                seen.add(p); print('=====SHADER',len(p)); print(p[:9000])
P
post shaders.txt shaders
for c in 0 1; do
  rm -rf ~/ffp /tmp/moz*; mkdir -p ~/ffp; echo 'user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false); user_pref("media.autoplay.default", 0); user_pref("media.ffmpeg.vaapi.force-surface-zero-copy", '$c');' > ~/ffp/user.js
  echo "directly=$c from $(up)" > r.txt; (MOZ_LOG="FFmpegVideo:5,Dmabuf:5,PlatformDecoderModule:4" MOZ_LOG_FILE=/tmp/moz firefox --profile ~/ffp "$H/like.html#av1_480p.mp4,9" > /dev/null 2>&1 &)
  for i in $(seq 1 13); do sleep 8; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); echo "$(up) $(xprop -id $T WM_NAME 2>/dev/null | cut -c1-120)" >> r.txt; done
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4; post r.txt directly-$c
  { grep -h "Surface pool size" /tmp/moz* | sed 's/.*Surface pool/Surface pool/' | sort | uniq -c | sort -rn | head -30; cat /tmp/moz* 2>/dev/null | cut -d']' -f2- | sed 's/0x[0-9a-f]*/P/g; s/[0-9a-f]*[0-9][0-9a-f]*/N/g' | sort | uniq -c | sort -rn | head -60 | cut -c1-230; } > r.txt; post r.txt log-$c
done
sudo -n sync; sudo -n poweroff
