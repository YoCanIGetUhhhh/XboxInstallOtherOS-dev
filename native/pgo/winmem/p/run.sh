#!/bin/bash
# run.sh ENGINE SECONDS [VAR=...] : the test of the addresses of Windows with several CPUs (SEED, CPUS, STEPS in thousands)
E=$1 S=$2; shift 2
env "$@" timeout $S /tmp/js/$E -L /home/claude/qtest/p100/pc-bios -accel tcg,thread=multi,tb-size=${TBS:-128} -M pc,usb=off -cpu max,-la57,-pku${SMAP} -smp ${CPUS:-2} -m 768 -nodefaults -kernel ${K:-/tmp/wp/wp.bin} -append "s=${SEED:-1} c=${CPUS:-2} n=${STEPS:-1000} u=${PROG:-0} r=${RARE:-1} x=${CODE:-0}" -display none -monitor none -serial stdio -no-reboot -device isa-debug-exit,iobase=0xf4,iosize=0x04 2>&1 | tr -d '\r'
