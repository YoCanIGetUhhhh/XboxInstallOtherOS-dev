#!/bin/bash
# bench.sh <name> <CPUs> <what> <VAR=value ...> : bench.cpio.gz on the engine, with the disk as the app attaches it
N=$1; C=$2; M=$3; shift 3; W=$(cygpath -m "$PWD"); echo "=== $N: $C CPUs, $*"
MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" timeout 200 ./app/gpu_runner.exe "$W/app/qemu_turbo.dll" "$W/out-$N.txt" qemu-system-x86_64 -L "$W/app/pc-bios" -M pc,usb=off -accel tcg,thread=multi,tb-size=256 \
  -cpu max,-la57,-pku,-3dnow,-3dnowext -smp $C -m 1024 -nodefaults -monitor none -serial "file:$W/serial-$N.txt" -display none -kernel vmlinuz -initrd bench.cpio.gz \
  -append "console=ttyS0 quiet loglevel=3 panic=-1 BM=$M" -object iothread,id=io0 -drive "file=$W/d.img,format=raw,if=none,id=hd0,cache=writeback,discard=unmap" -device virtio-blk-pci,drive=hd0,iothread=io0 -no-reboot > runner-$N.txt 2>&1
tr -d '\r' < serial-$N.txt | grep -a -v "reboot:\|^$"; grep -a "^disk:\|slept and was woken\|uwp_pin\|was on CPU" out-$N.txt | tail -8
