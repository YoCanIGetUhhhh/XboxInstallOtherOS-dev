#!/bin/bash
# runc.sh <name> cost <engine> <VAR=value ...>: what single steps of a kernel cost (native/pgo/winmem/p/wc.c), in steps of the time stamp counter
N=$1; E=$3; shift 3; W=$(cygpath -m "$PWD"); cp -f gpu_runner.exe app/; rm -f serial.txt out.txt
MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" timeout 100 app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp 2 -m 768 \
  -nodefaults -kernel "$W/wc.bin" -append "s=1 c=2" -monitor none -serial "file:$W/serial.txt" -display none -no-reboot -device isa-debug-exit,iobase=0xf4,iosize=0x04 > runner.txt 2>&1
echo "=== $N $E, code $?"; tr -d '\r' < serial.txt | grep -a -v "^$" | sed "s/^/COST $N $E: /"; wmic cpu get name 2>/dev/null | tr -d '\r' | grep -v "^$" | tail -1; true
