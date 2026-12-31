# In the installed Mint: which groups does Linux put its programs in, and what does that cost?
H=http://10.0.2.2:8000; cd /tmp
post() { wget -qO- --post-file="$1" $H/$2 > /dev/null; }
echo test | sudo -S true 2>/dev/null; xset s off -dpms 2>/dev/null; pkill -f mintwelcome; pkill -f mintreport; pkill -f mintUpdate
wget -qO gbench $H/gbench; chmod +x gbench; sleep 20
{ systemctl --version | head -1; uname -r; cat /proc/self/cgroup; for d in "" /user.slice /user.slice/user-1000.slice /system.slice; do echo "$d: $(cat /sys/fs/cgroup$d/cgroup.subtree_control)"; done
  echo "autogroup $(cat /proc/sys/kernel/sched_autogroup_enabled), preempt $(sudo -n cat /sys/kernel/debug/sched/preempt), slice $(sudo -n cat /sys/kernel/debug/sched/base_slice_ns)"; ls /run/systemd/generator*/ -d; find /run/systemd -name "*credential*" -o -name "*-.slice.d*" | head; systemctl show -p DisableControllers -- -.slice; systemctl --failed --no-legend | head -5
  ./gbench "as it is"; sudo -n sysctl -w kernel.sched_autogroup_enabled=0; sudo -n sh -c "echo $$ > /sys/fs/cgroup/cgroup.procs"; cat /proc/self/cgroup; ./gbench "outside all groups"; sudo -n sysctl -w kernel.sched_autogroup_enabled=1; } > flat.out 2>&1
post flat.out flat; sync; sudo -n sync; sudo -n poweroff
