# In the installed Mint: programs that fill the memory of the app, the memory valve, and whether everything still works afterwards
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
bal() { grep nr_balloon /proc/vmstat | awk '{print "lent by Linux: " $2 / 256 " MB"}'; free -m | sed -n 2,3p; }
echo test | sudo -S true 2>/dev/null; (while sleep 40; do sudo -n true; done) &
xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
for f in many.py fill.py; do wget -qO $f $H/$f; done
python3 many.py > c.txt 2>&1; post c.txt connections
# graphics memory: more than the Xbox has
{ bal; timeout 300 python3 fill.py 640 2 2 2>&1; bal; dmesg 2>/dev/null | tail -1; sudo -n dmesg | grep -i "virtio_gpu\|\*ERROR\|virgl\|balloon\|oom" | tail -8; } > g.txt 2>&1; post g.txt fill
# does the desktop still work?  A browser with some pages at the same time
(firefox $H/page.html > /dev/null 2>&1 &); sleep 45
{ timeout 300 python3 fill.py 1024 2 5 2>&1; bal; ps -eo pid,rss,comm --sort=-rss | head -6; sudo -n dmesg | grep -i "virtio_gpu\|\*ERROR\|virgl\|balloon\|oom" | tail -8; } > g.txt 2>&1; post g.txt fill-more
sleep 20; { bal; pgrep -a firefox | head -1; python3 many.py; } > h.txt 2>&1; post h.txt afterwards
sleep 60; bal > i.txt; post i.txt later
sudo -n sync; sudo -n poweroff
