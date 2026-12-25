# In the installed Mint: Wine and Lutris from Mint's own packages, Windows test programs, videos in Firefox, a first look at Lutris
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null
{ echo "start $(up)"; dpkg --print-foreign-architectures; sudo -n dpkg --add-architecture i386; sudo -n apt-get update 2>&1 | tail -2; echo "lists $(up)"
  sudo -n env DEBIAN_FRONTEND=noninteractive apt-get install -y lutris wine wine32:i386 2>&1 | grep -i "newly installed\|need to get\|disk space\|additional\|fetched\|error\|unable\|^E:\|held\|unmet" | cut -c1-250
  echo "installed $(up)"; wine --version; lutris --version 2>&1 | tail -1; ls -l /dev/ntsync 2>&1; df -h / | tail -1; dpkg -l | grep "^ii.*\(libva2\|va-drivers\|firefox \|mesa-libgallium\|ntsync\)" | awk '{print $2,$3}'; } > a.txt 2>&1; post a.txt apt
export WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d" WINEDEBUG=-all
a=$(up); wineboot -i > /dev/null 2>&1; echo "first start of Wine: $a to $(up)" > w.txt; post w.txt wineboot
for p in gltest gltest32 d3d9test d3d9test32 ddtest32 "scene9 30 300 300 100" "scene932 30 1000 100 300" calls; do set -- $p
  wget -qO $1.exe $H/win/$1.exe; { echo "$p from $(up)"; timeout 150 wine /tmp/$1.exe $2 $3 $4 $5 2>/dev/null | tr -d '\r' > g.txt; grep -v "OK " g.txt | tail -45; echo "end $(up)"; } > r.txt 2>&1; post r.txt $1
done
sudo -n dmesg | grep -i "virtio_gpu\|segfault\|\*ERROR" | tail -8 > d.txt; post d.txt dmesg
for d in ~/.mozilla/firefox/*/ ~/.config/mozilla/firefox/*/; do [ -f "$d/prefs.js" ] && printf 'user_pref("media.autoplay.default", 0);\nuser_pref("browser.aboutwelcome.enabled", false);\nuser_pref("datareporting.policy.dataSubmissionEnabled", false);\n' >> "$d/user.js" && echo "$d"; done > p.txt; post p.txt profile
for v in vp9_1080p30.webm h264_1080p30.mp4 av1_1080p30.mp4; do
  (firefox "$H/yt.html#$v" > f.txt 2>&1 &); { L=; for i in $(seq 50); do sleep 1; T=$(xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | tail -1); N=$(xprop -id $T WM_NAME 2>/dev/null | cut -d'"' -f2); [ "$N" != "$L" ] && echo "$i s: $N"; L="$N"; done; } > t.txt 2>&1; post t.txt video
  pkill -x firefox-bin; pkill -x firefox; pkill -f /firefox/; sleep 4
done
sudo -n sh -c "sync"; df -h / | tail -1 > k.txt; free -m >> k.txt; post k.txt end
(lutris > l.txt 2>&1 &); sleep 100; { xprop -root _NET_CLIENT_LIST | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME; done; tail -30 l.txt | cut -c1-200; df -h / | tail -1; ls ~/.local/share/lutris/runners/wine 2>/dev/null; } > m.txt 2>&1; post m.txt lutris
sudo -n poweroff
