#!/bin/bash
# runi.sh <name> int <engine> <CPUs> <functions of each CPU, thousands> <longest time between two interrupts, us> <sets> <VAR=value ...>: the functions of random instructions under interrupts (native/pgo/winmem/i)
N=$1; E=$3; C=$4; S=$5; U=$6; L=$7; shift 7; W=$(cygpath -m "$PWD"); cp -f gpu_runner.exe app/
for s in ${L//,/ }; do T=$(date +%s); rm -f serial.txt out.txt
  MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" timeout ${LIMIT:-900} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp $C -m 768 \
    -nodefaults -kernel "$W/wi-$s.bin" -append "s=$s c=$C n=$S t=$U w=${WHAT:-127}" -monitor none -serial "file:$W/serial.txt" -display none -no-reboot -device isa-debug-exit,iobase=0xf4,iosize=0x04 > runner.txt 2>&1
  R=$?; echo "=== $N $E, $C CPUs, functions $s: $(grep -a -o 'TEST PASS\|TEST FAIL' serial.txt | head -1) after $(( $(date +%s) - T )) s, code $R; $(tr -d '\r' < serial.txt | grep -a '^functions' | cut -c1-200)"; tr -d '\r' < serial.txt | grep -a "WRONG\|TRAP\|only\|^PART" | head -40 | cut -c1-240; [ $R = 124 ] && { tail -3 out.txt | cut -c1-500; tail -3 serial.txt; }
done; grep -a "time, all" out.txt | tail -1 | cut -c1-300; true
