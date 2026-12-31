#!/bin/bash
# run.sh <name> <engine> <CPUs> <steps of each CPU, thousands> <first seed> <last seed> <VAR=value ...>: the tiny system that uses addresses like Windows (native/pgo/winmem)
U=0; case " $* " in *" PROG=1 "*) U=1;; esac      # PROG=1: nearly only pages of programs
RARE=1; CODE=0; for x in "$@"; do case $x in RARE=*) RARE=${x#RARE=};; CODE=*) CODE=${x#CODE=};; esac; done      # RARE=n: only each nth change of the page tables
N=$1; E=$2; C=$3; S=$4; A=$5; B=$6; shift 6; W=$(cygpath -m "$PWD"); K=wp.bin; [ $C = 1 ] && K=wm.bin; cp -f gpu_runner.exe app/
for s in $(seq $A $B); do T=$(date +%s); rm -f serial.txt out.txt
  MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" timeout ${LIMIT:-900} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp $C -m 768 \
    -nodefaults -kernel "$W/$K" -append "s=$s c=$C n=$S u=$U r=$RARE x=$CODE" -monitor none -serial "file:$W/serial.txt" -display none -no-reboot -device isa-debug-exit,iobase=0xf4,iosize=0x04 > runner.txt 2>&1
  R=$?; echo "=== $N $E, $C CPUs, seed $s: $(grep -a -o 'TEST PASS\|TEST FAIL' serial.txt | head -1) after $(( $(date +%s) - T )) s, code $R"; tr -d '\r' < serial.txt | grep -a "WRONG\|last change\|TRAP\|waits\|only" | head -8 | cut -c1-420; [ $R = 124 ] && { tail -3 out.txt | cut -c1-500; tail -3 serial.txt; }
done; tr -d '\r' < serial.txt | tail -3 | cut -c1-400; grep -a "time, all" out.txt | tail -1 | cut -c1-300; true
