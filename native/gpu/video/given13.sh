# Debian 13 with XFCE and lightdm: do the settings that the app hands over reach the programs of the desktop?
V="PROTON\|GLIBC_TUN"
{ systemctl --version | head -1; cat /etc/debian_version; ls -l /etc/profile.d/ /etc/X11/Xsession.d/21xbox-vm /run/xbox-vm /run/environment.d 2>&1
echo "this script of the session: $(env | grep "$V" | tr '\n' ' ')"
for p in xfce4-session xfce4-panel xfdesktop Thunar; do for q in $(pgrep -x $p | head -1); do echo "$p: $(tr '\0' '\n' < /proc/$q/environ | grep "$V" | tr '\n' ' ')"; done; done
echo "services of the user: $(systemctl --user show-environment | grep "$V" | tr '\n' ' ')"
echo "login shell: $(bash -lc env | grep "$V" | tr '\n' ' ')"; systemctl status systemd-tmpfiles-setup --no-pager 2>&1 | grep -i "active\|fail\|error"; } 2>&1 | sed 's/^/XFF /'
