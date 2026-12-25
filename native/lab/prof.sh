#!/bin/bash
# prof.sh names... : where the time goes, by sampling (cpu-clock and, where they exist, counted instructions), for the same Firefox session.
# After lab.sh, in lab-work.
for ev in cpu-clock instructions; do
  sudo perf stat -e $ev true 2>&1 | grep -q "not supported" && continue
  for n in "$@"; do
    ST=; grep -q store=1 bin/$n.set && ST=$PWD/$n.store
    sudo env UWP_TB_STORE=$ST $(for x in $(cat bin/$n.set); do case $x in store=1|THP=*|smp=*|cpu=*|tb=*) ;; *) echo $x;; esac; done) perf record -q -e $ev -F 999 -o prof.$n \
      bin/$n -L src/pc-bios -accel tcg,thread=multi,tb-size=512 -M pc,usb=off -cpu max,-la57,-pku,-3dnow,-3dnowext -smp $SMP -m 2560 -nodefaults -kernel vmlinuz -initrd small.cpio \
      -drive file=ff.cpio,format=raw,if=virtio,readonly=on,file.locking=off -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 ffruns=$FFRUNS" -display none -monitor none -serial null -no-reboot > /dev/null 2>&1
    sudo perf script -i prof.$n -F period,ip,sym,dso 2>/dev/null > prof.$n.txt
  done
  echo "=== by $ev"; python3 $(dirname $0)/proftable.py $ev "$@"
done
