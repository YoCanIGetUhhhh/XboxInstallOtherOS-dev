#!/bin/bash
# Firefox in a window, drawn by the virtual graphics card with the same graphics files as on the Xbox (here on Windows' software renderer).
# Usage, in a folder with app/, gpu_runner.exe, vmlinuz-gpu, small.cpio and xff.cpio:  fftest.sh <engine> <ANGLE suffix or "-"> <smooth: 1 or 0> "<kernel arguments>"
# Pictures of the screen come as text lines "XFFSHOT <base64>", see /xff/init-xff.sh.
E=$1; S=$2; [ "$S" = "-" ] && S=; M=$3; A=$4
CPU=max,-la57,-pku; [ "$E" = turbo -o "$E" = quick ] && CPU=max,-la57,-pku,-3dnow,-3dnowext
cp -f gpu_runner.exe app/; rm -f out.txt serial.txt runner.txt prof.txt
W=$(cygpath -m "$PWD")
echo "=== Firefox: engine $E, ANGLE '${S:-old}', smooth $M, $A"
UWP_GLPROF="$W/prof.txt" UWP_ANGLE_SUFFIX=$S UWP_GPU_SMOOTH=$M UWP_GPU_TIMING=1 $ENVS timeout ${LIMIT:-600} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
  -M pc,usb=off,hpet=off -accel tcg,thread=multi,tb-size=512 -cpu $CPU -smp 3 -m 3072 -nodefaults -monitor none -serial "file:$W/serial.txt" \
  -display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720 -kernel vmlinuz-gpu -initrd small.cpio \
  -drive "file=$W/xff.cpio,format=raw,if=virtio,readonly=on" -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 tsc=reliable $A" -no-reboot > runner.txt 2>&1
echo "exit $?"
grep -a "^XFF" serial.txt | tr -d '\r'
grep -aq "XFF.* END" serial.txt || { echo "--- runner:"; tail -n 15 runner.txt; echo "--- guest:"; tail -c 1500 serial.txt; }
echo "--- engine:"; grep -av "Supports readback\|Host feature\|gputime" out.txt | sort | uniq -c | sort -rn | head -n 60 | cut -c1-600
echo "--- graphics calls:"; cut -c1-700 prof.txt | head -n 400
