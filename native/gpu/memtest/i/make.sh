#!/bin/bash
# make.sh : wi-SEED.bin for all lines of sets.txt (SEED FUNCTIONS KIND)
set -e
gcc -O1 -mno-avx -c ref.c -o ref.o; gcc -c -o starti.o starti.S
gcc -O2 -c -ffreestanding -fno-pic -mcmodel=kernel -mno-red-zone -mgeneral-regs-only -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -fno-builtin -o wi.o wi.c
while read -r s n k; do python3 gen.py $s $n $k > code.S; gcc -c code.S -o code.o; gcc -no-pie ref.o code.o -o ref 2>/dev/null; timeout 60 ./ref > ref.S; gcc -c ref.S -o refs.o; ld -nostdlib -z max-page-size=4096 -T wi.ld -o wi.elf starti.o wi.o code.o refs.o 2>/dev/null; objcopy -O binary wi.elf wi-$s.bin; cp ref ref-$s; done < sets.txt; ls -la wi-*.bin
