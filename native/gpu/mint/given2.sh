# short: which settings are there, and does everything start as always when the link leads nowhere?
H=http://10.0.2.2:8000; cd /tmp
echo test | sudo -S true 2>/dev/null
{ ls -l /etc/profile.d/xbox-vm.sh /etc/X11/Xsession.d/21xbox-vm; ls /run/xbox-vm; for p in xfce4-session xfce4-panel xfdesktop; do echo "$p: $(tr '\0' '\n' < /proc/$(pgrep -x $p | head -1)/environ | grep "PROTON\|GLIBC_TUN" | tr '\n' ' ')"; done; echo "login shell: $(bash -lc 'env' 2>&1 | grep "PROTON\|GLIBC_TUN\|rror\|No such" | tr '\n' ' ')"
  systemctl --failed --no-legend | head -5; systemctl --user --failed --no-legend | head; grep -i "xbox\|21xbox" ~/.xsession-errors | head -5; } > r.txt 2>&1; wget -qO- --post-file=r.txt $H/given2 > /dev/null
sudo -n sync; sudo -n poweroff
