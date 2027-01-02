# A page with a moving picture, like Steam while it downloads, and three programs that want all CPUs: how much work gets done in a minute?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
cat > work.py <<'E'
import sys, time
t = time.time(); n = 0
while time.time() - t < float(sys.argv[1]):
    for i in range(20000): pass
    n += 1
print(n)
E
work() { for i in 1 2 3; do python3 work.py $1 > w$i.txt & done; sleep $(($1 + 3)); cat w1.txt w2.txt w3.txt | tr '\n' ' '; }
firefox --new-window $H/calm.html > /dev/null 2>&1 &
sleep 60; grep -q . /proc/loadavg
{ echo "with the page, from $(cut -d' ' -f1 /proc/uptime)"; work 70; echo; } > r.txt 2>&1; post r.txt page
sleep 4; { echo "again, from $(cut -d' ' -f1 /proc/uptime)"; work 70; echo; } > r.txt 2>&1; post r.txt page2
pkill -f firefox; sleep 5; firefox --new-window $H/calmfilm.html > /dev/null 2>&1 &
sleep 20; { echo "with a silent film, from $(cut -d' ' -f1 /proc/uptime)"; work 40; echo; } > r.txt 2>&1; post r.txt film2
sudo -n sync; sudo -n poweroff
