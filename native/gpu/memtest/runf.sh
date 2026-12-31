#!/bin/bash
# runf.sh <name> ft <engine> <CPUs> <seconds> <r or r32> <first seed> <last seed> <VAR=value ...>: pages of programs in Linux (native/pgo/winmem/x/ft.c)
N=$1; E=$3; C=$4; S=$5; B=$6; A=$7; Z=$8; shift 8; W=$(cygpath -m "$PWD"); cp -f gpu_runner.exe app/
[ -f vmlinuz ] || python ../native/gpu/bench/get_kernel.py vmlinuz http://azure.archive.ubuntu.com/ubuntu noble-updates || python ../native/gpu/bench/get_kernel.py vmlinuz http://archive.ubuntu.com/ubuntu noble-updates
for s in $(seq $A $Z); do T=$(date +%s); rm -f serial.txt out.txt
  MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" timeout ${LIMIT:-300} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off,hpet=off -accel tcg,thread=multi,tb-size=512 -cpu max,-3dnow,-3dnowext,-la57,-pku -smp $C -m 1024 \
    -nodefaults -kernel "$W/vmlinuz" -initrd "$W/ft-$B.cpio.gz" -append "console=ttyS0 quiet loglevel=3 panic=-1 -- $S 5 $s" -monitor none -serial "file:$W/serial.txt" -display none -no-reboot > runner.txt 2>&1
  R=$?; echo "=== $N $E, $C CPUs, $B, $*, seed $s: $(grep -a -o 'FAR TEST.*' serial.txt | tr -d '\r' | tr '\n' ' ') after $(( $(date +%s) - T )) s, code $R"; tr -d '\r' < serial.txt | grep -a "WRONG\|BUG\|panic\|Oops" | head -8 | cut -c1-300; [ $R = 124 ] && { tail -3 out.txt | cut -c1-500; tail -3 serial.txt; }
done; tr -d '\r' < serial.txt | tail -3 | cut -c1-300; grep -a "addresses:" out.txt | tail -1 | cut -c1-400; true
