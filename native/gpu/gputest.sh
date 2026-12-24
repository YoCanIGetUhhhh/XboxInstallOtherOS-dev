#!/bin/bash
# Test of the GPU mode on the build machine (Windows, ANGLE on Direct3D 11's software renderer).
# Usage, in a folder with app/ (files of the app's package), gpu_runner.exe, vmlinuz-gpu, small.cpio and gpu.cpio:
#   gputest.sh <engine name> <ANGLE suffix or "-"> <smooth: 1 or 0> <seconds per scene>
E=$1; S=$2; [ "$S" = "-" ] && S=; M=$3; D=${4:-3}
CPU=max,-la57,-pku; [ "$E" = turbo -o "$E" = quick ] && CPU=max,-la57,-pku,-3dnow,-3dnowext
cp -f gpu_runner.exe app/; rm -f out.txt serial.txt runner.txt
W=$(cygpath -m "$PWD")
UWP_ANGLE_SUFFIX=$S UWP_GPU_SMOOTH=$M UWP_GPU_TIMING=1 timeout ${LIMIT:-300} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
  -M pc,usb=off,hpet=off -accel tcg,thread=multi,tb-size=512 -cpu $CPU -smp 3 -m 2048 -nodefaults -monitor none -serial "file:$W/serial.txt" \
  -display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720 -kernel vmlinuz-gpu -initrd small.cpio \
  -drive "file=$W/gpu.cpio,format=raw,if=virtio,readonly=on" -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 dur=$D" -no-reboot > runner.txt 2>&1
R=$?
echo "=== engine $E, ANGLE '${S:-old}', smooth $M: exit $R"
grep -a "^GPUTEST" serial.txt | tr -d '\r'
if ! grep -aq "GPUTEST-END" serial.txt; then
  echo "--- runner:"; tail -n 15 runner.txt; echo "--- engine:"; tail -n 40 out.txt; echo "--- guest:"; tail -c 1500 serial.txt
else
  grep -a "egl:\|smooth\|gputime" out.txt | head -n 12; grep -a gputime out.txt | tail -n 3
fi
