# The newest Firefox of Mint (what the update manager installs), then films as in like.sh on a white page
H=http://10.0.2.2:8000; cd /tmp
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
{ echo "before: $(dpkg-query -W -f '${Version}' firefox)"; sudo apt-get update -qq 2>&1 | tail -2; sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -q firefox 2>&1 | tail -2; echo "now: $(dpkg-query -W -f '${Version}' firefox)"; } > /tmp/v.txt
wget -qO- --post-file=/tmp/v.txt $H/firefox-version > /dev/null
wget -qO- $H/like.sh | LIGHT=1 STEP=10 LOOPS="1 2 3 4 5 6 7 8 9 10 11 12 13" FILMS=av1_480p.mp4 sh
