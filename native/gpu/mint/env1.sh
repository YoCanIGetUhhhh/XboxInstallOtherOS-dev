# one line for all Windows games: does it reach programs after the next login?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null
{ echo "before: $(env | grep PROTON)"; echo PROTON_USE_WINED3D=1 | sudo tee -a /etc/environment; cat /etc/environment; } > r.txt 2>&1; post r.txt set
sudo -n sync; sudo -n poweroff
