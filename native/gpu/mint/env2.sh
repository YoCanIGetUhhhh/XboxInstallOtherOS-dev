H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null
{ echo "terminal: $(env | grep PROTON)"; echo "panel: $(tr '\0' '\n' < /proc/$(pgrep -x xfce4-panel | head -1)/environ | grep PROTON)"
  (steam > s.txt 2>&1 &); k=0; while [ $k -lt 120 ] && ! pgrep -x steam > /dev/null; do sleep 1; k=$((k+1)); done; sleep 10; for p in $(pgrep -x steam); do echo "steam: $(tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep PROTON)"; done; } > r.txt 2>&1; post r.txt after
sudo -n sync; sudo -n poweroff
