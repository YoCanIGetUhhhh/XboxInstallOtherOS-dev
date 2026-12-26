# In the installed Mint: when does the pointer go away by itself?  Films in full screen (Firefox, the player of Mint), typing in Firefox, a video in a page.
# The hand moves the mouse for 3 s, 21 s apart; the app's rule for the mouse is on all the time.
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
up() { cut -d' ' -f1 /proc/uptime | cut -d. -f1; }
till() { while [ $(up) -lt $1 ]; do sleep 1; done; }
wins() { xprop -root _NET_CLIENT_LIST 2>/dev/null | grep -o "0x[0-9a-f]*" | while read w; do xprop -id $w WM_NAME 2>/dev/null | cut -d'"' -f2; done | tr '\n' '|'; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
echo "1 2" > a.txt; wget -qO- --post-file=a.txt $H/file/auto.txt > /dev/null
mkdir -p ~/ffp; echo 'user_pref("full-screen-api.allow-trusted-requests-only", false); user_pref("browser.aboutwelcome.enabled", false); user_pref("datareporting.policy.dataSubmissionEnabled", false); user_pref("browser.shell.checkDefaultBrowser", false);' > ~/ffp/user.js
{ echo "film in Firefox from $(up)"; (firefox --profile ~/ffp $H/film.html > /dev/null 2>&1 &); till 215; wins; echo; till 255; wins; echo; echo "end $(up)"; pkill -f firefox; sleep 3; } > r.txt 2>&1; post r.txt film-firefox
{ echo "writing in Firefox from $(up)"; (firefox --profile ~/ffp $H/write.html > /dev/null 2>&1 &); till 335; wins; echo; echo "end $(up)"; pkill -f firefox; sleep 3; } > r.txt 2>&1; post r.txt write-firefox
{ echo "film in the player of Mint from $(up)"; wget -qO film.webm $H/vp9_1080p30.webm; (celluloid --mpv-fs=yes --mpv-loop=inf film.webm > /dev/null 2>&1 &); till 420; echo "end $(up)"; pkill celluloid; sleep 3; } > r.txt 2>&1; post r.txt film-player
{ echo "terminal from $(up)"; sleep 20; echo "end $(up)"; } > r.txt 2>&1; post r.txt terminal
sudo -n sync; sudo -n poweroff
