# The first start of Lutris after its installation: it gets its own programs from the network
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
(lutris -d > l.txt 2>&1 &); k=0; last=x
while [ $k -lt 16 ]; do sleep 15; k=$((k+1)); n=$(du -sm ~/.local/share/lutris 2>/dev/null | cut -f1); [ $k -gt 6 ] && [ "$n" = "$last" ] && break; last=$n; done
{ echo "after $((k*15)) s: $last MB"; ls ~/.local/share/lutris/runtime ~/.local/share/lutris/runners/* 2>&1 | head -40; tail -12 l.txt | cut -c1-200; } > r.txt 2>&1; post r.txt lutris-first
pkill -f bin/lutris; sleep 4; sudo -n sync; sudo -n poweroff
