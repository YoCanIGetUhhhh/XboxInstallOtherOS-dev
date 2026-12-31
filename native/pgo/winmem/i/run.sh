#!/bin/bash
# run.sh ENGINE SECONDS [VAR=...] : the test of interrupts (SEED, CPUS, STEPS in thousands, T longest time in us, WHAT bits)
E=$1 S=$2; shift 2
env "$@" timeout $S /tmp/js/$E -L /home/claude/qtest/p100/pc-bios -accel tcg,thread=multi,tb-size=${TBS:-256} -M pc,usb=off -cpu max,-la57,-pku -smp ${CPUS:-1} -m 768 -nodefaults -kernel ${K:-/tmp/wi/wi.bin} -append "s=${SEED:-1} c=${CPUS:-1} n=${STEPS:-100} t=${T:-100} w=${WHAT:-127}" -display none -monitor none -serial stdio -no-reboot -device isa-debug-exit,iobase=0xf4,iosize=0x04 2>&1 | tr -d '\r'
