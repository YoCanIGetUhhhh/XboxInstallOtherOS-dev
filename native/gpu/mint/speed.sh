# In the installed Mint: how fast programs run that only compute (with much memory, like a big game), alone and beside others; what interrupts cost; how soon another program answers
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
for p in big32 gaps; do wget -qO $p $H/$p; chmod +x $p; done; sleep 20
{ uname -r; ./gaps; } > r.txt 2>&1; post r.txt interrupts
big() { for i in 1 2 3; do ./big32 | sed -n 's/^GAME .* \([0-9.]*\) ms.*/\1/p' | tr '\n' ' '; echo; done; }
big > r.txt 2>&1; post r.txt alone
{ ./gaps spin 25 & ./gaps spin 25 & big; wait; } > r.txt 2>&1; post r.txt beside-two
./gaps pp > r.txt 2>&1; post r.txt answers
grep "LOC:\|RES:\|CAL:\|TLB:" /proc/interrupts > r.txt; uptime >> r.txt; post r.txt counts
sudo -n sync; sudo -n poweroff
