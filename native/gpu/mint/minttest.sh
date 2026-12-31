#!/bin/bash
# The real ISO of Linux Mint on the engine of the app's package, started like "Boot from ISO" in the app.
# Usage, in a folder with app/, gpu_runner.exe, mint.iso:  minttest.sh <engine> <seconds> <script> "<VAR=value ...>" <boot: d or c>
E=$1; T=$2; S=$3; V=$4; B=${5:-d}
CPU=max,-la57,-pku; [ "$E" = turbo -o "$E" = quick -o "$E" = base ] && CPU=max,-la57,-pku,-3dnow,-3dnowext
SM=; for x in $V; do case $x in SMB=*) SM="-smbios type=11,value=$(tr -d '\r\n' < ${x#SMB=})";; SMBF=*) SM="-smbios type=11,path=$(cygpath -m "$PWD")/${x#SMBF=}";; SMBG=*) SM="$SM -smbios type=11,path=$(cygpath -m "$PWD")/${x#SMBG=}";; EVERY=*) EVERY=${x#EVERY=};; SMP=*) SMP=${x#SMP=};; TBS=*) TBS=${x#TBS=};; MEM=*) MEM=${x#MEM=};; DISKGB=*) DISKGB=${x#DISKGB=};; OPTIO=*) OPTIO=,opt_io_size=${x#OPTIO=};; SWAPGB=*) SWAPGB=${x#SWAPGB=};; VALVE=*) VALVE="-device virtio-balloon-pci,id=bal0,deflate-on-oom=on,addr=0x11";; esac; done
# PROF=1: a profile of the virtual CPUs (only with a quick engine)
rm -f prof.bin marks.txt kallsyms maps-*; case " $V " in *" PROF=1 "*) V="$V UWP_PROF=$(cygpath -m "$PWD")/prof.bin";; esac
cp -f gpu_runner.exe app/; [ -f x3d_quick.dll ] && { if [ "$E" = quick ]; then cp -f x3d_quick.dll app/x3d.dll; else cp -f x3d_other.dll app/x3d.dll; fi; }; rm -rf out.txt runner.txt mouselog.txt auto.txt shots; mkdir shots; W=$(cygpath -m "$PWD")
[ -f vm2.img ] || { : > vm2.img; fsutil sparse setflag vm2.img; truncate -s ${DISKGB:-40}G vm2.img; }
CD="-cdrom $W/mint.iso -boot order=d,menu=on"; [ "$B" = c ] && CD="-boot order=c"
rm -f posted.txt; python "$(dirname "$0")/serve.py" "$(cygpath -m "$(dirname "$0")")" "$W" > /dev/null 2>&1 & WEB=$!
rm -f netserve.txt; python "$(dirname "$0")/netserve.py" 8001 > netserve.txt 2>&1 & WEB="$WEB $!"
sleep 3; cat netserve.txt; python -c "
import socket; s = socket.create_connection(('127.0.0.1', 8001), 5); s.sendall(b'hello\n'); print('net server:', s.recv(20))"
NB=-no-reboot; case " $V " in *" RST="*) NB=;; esac      # RST=1: Linux may start itself again
# SC=1: the store of compiled graphics programs, which the app keeps from one start to the next
case " $V " in *" SC="*) mkdir -p sc; V="$V UWP_SHADER_CACHE=$W/sc"; echo "store of graphics programs: $(ls sc | wc -l) files";; esac
echo "=== Mint: engine $E, $T s, $S, $V, boot $B"
# SWAPGB=n: a second disk with memory that Linux can put aside, made anew at each start, as the app does it
SW=; rm -f swap.img; [ -n "$SWAPGB" ] && { : > swap.img; fsutil sparse setflag swap.img; python -c "
import struct, os, base64; n = $SWAPGB << 30; f = open('swap.img', 'r+b'); f.truncate(n); h = bytearray(4096); struct.pack_into('<III', h, 1024, 1, n // 4096 - 1, 0); h[1036:1052] = os.urandom(16); h[1052:1060] = b'XBOXSWAP'; h[4086:4096] = b'SWAPSPACE2'; f.write(h); f.close()
open('fstab.txt', 'w').write('io.systemd.credential.binary:fstab.extra=' + base64.b64encode(b'/dev/disk/by-id/virtio-XBOXSWAP none swap defaults,nofail,pri=10,x-systemd.device-timeout=10s 0 0\n').decode())"
SW="-smbios type=11,path=$(cygpath -m "$PWD")/fstab.txt -drive file=$W/swap.img,format=raw,if=none,id=sw0,cache=writeback,discard=unmap -device virtio-blk-pci,drive=sw0,serial=XBOXSWAP,iothread=io0$OPTIO"; }
MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env UWP_GPU_TIMING=1 $V ${S:+UWP_SCRIPT=$W/$S} UWP_SHOTS="$W/shots" UWP_SHOT_EVERY=${EVERY:-10} UWP_PANEL=1 UWP_ANGLE_SUFFIX=_new UWP_GPU_SMOOTH=1 timeout $T app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
  -M pc,usb=off $SM -accel tcg,thread=multi,tb-size=${TBS:-512} -cpu $CPU -smp ${SMP:-3} -m ${MEM:-3072} -nodefaults -monitor none -serial none -display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720 \
  -drive "file=$W/vm2.img,format=raw,if=none,id=hd0,cache=writeback,discard=unmap" -object iothread,id=io0 -device virtio-blk-pci,drive=hd0,serial=VM2,iothread=io0$OPTIO,bootindex=$([ "$B" = c ] && echo 0 || echo 5) $CD \
  $SW -netdev user,id=n0 -device virtio-net-pci,netdev=n0,romfile=,addr=0x10 $VALVE -device virtio-tablet-pci -audiodev xaudio2,id=snd0 -device intel-hda -device hda-output,audiodev=snd0 $NB > runner.txt 2>&1
echo "exit $?"; [ -f broken.txt ] && { python "$(dirname "$0")/../broken.py" broken.txt "app/qemu_$E.dll" || cat broken.txt; }; rm -f broken.txt; kill $WEB 2>/dev/null; [ -f posted.txt ] && tr -d "\r" < posted.txt | sed "s/^/POST /"
python - <<'PY'
import glob, base64, io, os
from PIL import Image
last = None
for f in sorted(glob.glob("shots/*.bmp")):
    im = Image.open(f).convert("RGB"); im = im.resize((im.width * 2 // 3, im.height * 2 // 3)); raw = im.resize((64, 36)).tobytes()
    if last is not None and sum(abs(a - b) for a, b in zip(raw, last)) < 900: continue
    last = raw; b = io.BytesIO(); im.save(b, "JPEG", quality=60); d = base64.b64encode(b.getvalue()).decode(); n = os.path.basename(f)[:-4]
    print("XFF 0 SHOT %s %d" % (n, len(d)))
    for i in range(0, len(d), 200): print("XFFSHOT " + d[i:i + 200])
    print("XFF 0 SHOTEND " + n)
PY
grep -a "script\|^memory\|returned" runner.txt | uniq | tail -80; [ -f mouselog.txt ] && head -${MOUSE_LINES:-120} mouselog.txt; [ -n "$TIMES" ] && grep -a -A400 "time, minute $TIMES" out.txt | cut -c1-400 | head -90; grep -a "after a click\|info: game: .*\(starts\|ended after\|in vain\)" out.txt | head -80 | cut -c1-700; grep -av "Supports readback\|Host feature\|egl: context\|gputime" out.txt | sort | uniq -c | sort -rn | head -n 70 | cut -c1-500; echo "--- in time order:"; grep -a "^time, \|^disk: \|^translations\|^graphics\|gputime\|^video\|^memory\|^main \|^screen\|^timers\|^straight\|info: straight\|info: graphics\|info: game\|warning: CPU\|addresses: " out.txt | cut -c1-400; grep -a "^PROGRAM\|^GLSL[VF]|\|^HLSL[VF]|" out.txt | head -${PROGRAM_LINES:-2600} | cut -c1-600; grep -a "^video: \(look\|drawn\|the screen\)\|^d3d: \|info: code: " out.txt | cut -c1-900 | head -${LOOK_LINES:-90} | sed 's/^/LOOK /'; grep -a "^egl: shader cache" out.txt | tail -2; [ -d sc ] && echo "store of graphics programs: $(ls sc | wc -l) files at the end"; ls -las vm2.img; python -c "import ctypes;h=ctypes.c_ulong();f=ctypes.windll.kernel32.GetCompressedFileSizeW;f.restype=ctypes.c_ulong;l=f('vm2.img',ctypes.byref(h));print('space used by the disk file: %.2f GB'%(((h.value<<32)+l)/2**30))"
if [ -f prof.bin ]; then ls -l prof.bin; python "$(dirname "$0")/../prof_report.py" prof.bin "app/qemu_$E.dll" . > prof.txt 2>&1; case " $V " in *" BRIEF=1 "*) awk '/^PROF =====/{print "\n" $0; f=0} /^PROF ALL/{print} /^PROF --/{f=0} /work of the engine outside|helpers of the engine|programs of the guest and their|functions of Linux|new blocks:|main loop, with/{f=1; n=0} f && n<22 {print; n++}' prof.txt | cut -c1-170;; *) cut -c1-260 prof.txt | head -900;; esac; fi
python "$(dirname "$0")/../names.py" out.txt "app/qemu_$E.dll" 2>&1 | tail -12
exit 0
