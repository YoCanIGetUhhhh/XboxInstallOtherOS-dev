#!/bin/busybox sh
# How fast are the things that only the kernel and the virtual CPUs do: wake-ups between programs, system calls, new programs, many programs at once
/bin/busybox --install -s /usr/bin 2>/dev/null
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t devtmpfs dev /dev 2>/dev/null; mkdir -p /tmp /run; mount -t tmpfs tmp /tmp
exec > /dev/console 2>&1
export HOME=/root PATH=/usr/bin:/usr/sbin LANG=C.UTF-8
arg() { sed -n "s/.*\b$1=\([^ ]*\).*/\1/p" /proc/cmdline; }
P=$(ls /usr/lib/linux-tools-*/perf | head -1); chmod +x /pp; mkdir -p /tmp/d; ldconfig 2>/dev/null
echo "KERN $(uname -r), $(nproc) CPUs, threads of core 0: $(cat /sys/devices/system/cpu/cpu0/topology/thread_siblings_list), $(cut -c1-60 /sys/devices/system/cpu/vulnerabilities/spectre_v2)"
up() { cut -d' ' -f1 /proc/uptime; }
since() { awk -v a=$1 '{printf "%.2f", $1-a}' /proc/uptime; }
[ $(nproc) -gt 1 ] && for r in 1 2 3; do /pp 3000 | sed 's/^/KERN /'; done
for r in 1 2 3; do
  a="syscall $($P bench syscall basic -l 1000000 2>&1 | awk '/usecs\/op/{print $1}')"
  a="$a, pipe one cpu $(taskset -c 0 $P bench sched pipe -l 30000 2>&1 | awk '/usecs\/op/{print $1}')"
  a="$a, pipe $($P bench sched pipe -l 5000 2>&1 | awk '/usecs\/op/{print $1}')"
  a="$a, messages $($P bench sched messaging -g 4 -l 60 2>&1 | awk '/Total time/{print $3}')"
  a="$a, fork $($P bench syscall fork -l 1500 2>&1 | awk '/usecs\/op/{print $1}')"
  t=$(up); for i in $(seq 300); do cp /init /tmp/d/f$i; done; ls -lR /usr > /dev/null; rm -r /tmp/d/*; a="$a, files $(since $t)"
  echo "KERN $a"
done
# many programs that only calculate: 1, 2, ... 6 at once
head -c 12000000 /dev/urandom > /tmp/big
for n in 1 2 3 4 6; do t=$(up); for i in $(seq $n); do gzip -c /tmp/big > /dev/null & done; wait; echo "KERN $n calculations at once: $(since $t) s"; done
echo "KERN END"; poweroff -f
