#!/bin/bash
# run.sh <name> <seconds> <engine> <CPUs> <VAR=value ...>: the small Windows in the engine, with the devices that the app gives a machine for Windows.  It ends when Windows restarts (a crash).
N=$1; T=$2; E=$3; C=$4; shift 4; W=$(cygpath -m "$PWD"); rm -rf shots; mkdir shots; rm -f run.vhd; cp winre.vhd run.vhd; cp -f gpu_runner.exe app/
echo "=== $N: engine $E, $C CPUs, $T s, $*"; S=$(date +%s)
# HAND=1: the mouse moves all the time, HAND=2: a little every 20 s; the engine chooses the kind of mouse itself, like in the app
rm -f auto.txt; case " $* " in *" HAND="*) H=$(echo " $* " | sed 's/.* HAND=\([0-9]\).*/\1/'); echo "1 $H" > auto.txt;; esac
if [ $E = msys ]; then      # QEMU as MSYS2 has it, without any change of ours
  export PATH=/c/msys64/ucrt64/bin:$PATH; python qmpshots.py $T ${EVERY:-10} > runner-$N.txt 2>&1 &
  env "$@" timeout $T /c/msys64/ucrt64/bin/qemu-system-x86_64.exe -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp $C -m 2816 -nodefaults -monitor none -serial "file:serial-$N.txt" -rtc base=localtime \
    -display none -device VGA,edid=on,xres=1280,yres=720 -qmp tcp:127.0.0.1:4455,server=on,wait=off -drive "file=run.vhd,format=raw,if=ide,index=0" -netdev user,id=n0 -device e1000,netdev=n0,romfile=,addr=0x10 \
    -device virtio-tablet-pci -audiodev none,id=snd0 -device intel-hda -device hda-output,audiodev=snd0 -device virtio-balloon-pci,id=bal0,deflate-on-oom=on,addr=0x11 -no-reboot > out-$N.txt 2>&1
else
DA=(-drive "file=$W/run.vhd,format=raw,if=ide,index=0")      # DISK=ahci, DISK=nvme: another kind of disk
case " $* " in *" DISK=ahci "*) DA=(-device ich9-ahci,id=ahci -drive "file=$W/run.vhd,format=raw,if=none,id=d0" -device ide-hd,drive=d0,bus=ahci.0,bootindex=0);; *" DISK=nvme "*) DA=(-drive "file=$W/run.vhd,format=raw,if=none,id=d0" -device nvme,drive=d0,serial=VM1,bootindex=0);; esac
NO=; case " $* " in *" NET4 "*|*" NET4=1 "*) NO=,ipv6=off;; esac      # NET4=1: without IPv6
CARD=$(echo " $* " | sed -n 's/.* CARD=\([^ ]*\).*/\1/p')
[ -f big.bin ] || { head -c 104857600 /dev/urandom > big.bin; echo 1 > small.bin; (python -m http.server 8000 > web.txt 2>&1 &); sleep 1; }
MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env "$@" UWP_SHOTS="$W/shots" UWP_SHOT_EVERY=${EVERY:-10} UWP_PANEL=1 UWP_ANGLE_SUFFIX=_new UWP_GPU_SMOOTH=1 timeout $T app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out-$N.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
  -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp $C -m 2816 -nodefaults -monitor none -serial "file:$W/serial-$N.txt" -rtc base=localtime \
  -display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720 "${DA[@]}" -netdev user,id=n0$NO -device ${CARD:-e1000},netdev=n0,romfile=,addr=0x10 \
  -device virtio-tablet-pci -audiodev none,id=snd0 -device intel-hda -device hda-output,audiodev=snd0 -device virtio-balloon-pci,id=bal0,deflate-on-oom=on,addr=0x11 -no-reboot > runner-$N.txt 2>&1
fi
R=$?; echo "=== $N ended after $(( $(date +%s) - S )) s, code $R (124: the time was over)"
if [ $R != 0 ] && [ $R != 124 ]; then echo "--- the engine itself has ended:"; tail -6 out-$N.txt | cut -c1-700; tail -4 runner-$N.txt | cut -c1-500; echo "---"; fi
powershell -NoProfile -ExecutionPolicy Bypass -File readlog.ps1 2>&1 | tr -d '\r\0' > log-$N.txt; grep -a "^net: \|Descript\|IPv4\|IPv6\|DNS Serv\|fec0\|10.0.2\|PCI" log-$N.txt | head -60; grep -a "^cost: \|^clock: \|^memory: \|^disk: \|cannot" log-$N.txt; grep -a " work:" log-$N.txt | sed -n '1,4p;$p'; grep -a "wrong [1-9]" log-$N.txt | head -5
[ $E = msys ] && head -5 runner-$N.txt; grep -a "now " mouselog.txt 2>/dev/null | head -4; grep -a "slept although\|Windows\|rror\|time, minute\|waited for\|exception\|longest work of the main\|^addresses: \|busiest" out-$N.txt | tail -${LINES_OUT:-14} | cut -c1-400
python - "$N" <<'PYEOF'
import glob, sys, io, base64
from PIL import Image
f = sorted(glob.glob("shots/host-*.bmp") + glob.glob("shots/host-*.ppm"), key=lambda x: int(x.split("-")[-1][:-4])); last = None; pick = []
for i in sorted(set([len(f) * k // 4 for k in range(1, 4)] + [len(f) - 2, len(f) - 1])):
    if 0 <= i < len(f): pick.append(f[i])
for p in pick:
    b = io.BytesIO()
    try: Image.open(p).load()
    except OSError: continue        # not written completely
    Image.open(p).convert("RGB").resize((960, 540)).save(b, "JPEG", quality=55); d = base64.b64encode(b.getvalue()).decode(); n = sys.argv[1] + "-" + p.split("-")[-1][:-4]
    print("XFF 0 SHOT %s %d" % (n, len(d)))
    for i in range(0, len(d), 200): print("XFFSHOT " + d[i:i + 200])
    print("XFF 0 SHOTEND " + n)
PYEOF
