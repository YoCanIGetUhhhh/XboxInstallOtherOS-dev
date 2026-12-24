#!/bin/bash
# run.sh <engine> <processors> "<VAR=value ...>" "<kernel arguments>" : in a folder with app/, gpu_runner.exe, vmlinuz-gpu, kern.cpio
E=$1; S=$2; V=$3; A=$4; W=$(cygpath -m "$PWD"); cp -f gpu_runner.exe app/; rm -f kout.txt kser.txt
echo "=== kernel: engine $E, -smp $S, $V, $A"
MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env $V timeout 420 app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/kout.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off -accel tcg,thread=multi,tb-size=512 \
  -cpu max,-la57,-pku,-3dnow,-3dnowext -smp $S -m 2048 -nodefaults -monitor none -serial "file:$W/kser.txt" -display none -vga std -kernel vmlinuz-gpu -initrd kern.cpio \
  -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 $A" -no-reboot > krun.txt 2>&1
grep -a "^KERN" kser.txt | tr -d '\r'; grep -aq "KERN END" kser.txt || { tail -n 5 krun.txt; tail -n 10 kout.txt; tail -c 1500 kser.txt; }
grep -a "uwp_pin" kout.txt | head -8
