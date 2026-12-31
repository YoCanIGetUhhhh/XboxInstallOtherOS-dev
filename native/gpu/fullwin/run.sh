#!/bin/bash
# run.sh <name> <seconds> <engine> <CPUs> <VAR=value ...>: first start (devices are set up), then the desktop for <seconds>, with the devices that the app gives a machine for Windows
N=$1; T=$2; E=$3; C=$4; shift 4; W=$(cygpath -m "$PWD"); D=$(tr -d '\r\n' < vhd.txt | tr '\\' '/'); cp -f gpu_runner.exe app/
start() {   # start <name> <seconds>: until Windows restarts
  rm -rf shots; mkdir shots; echo "=== $1: engine $E, $C CPUs, $2 s, $V"; S=$(date +%s); rm -f auto.txt; case " $V " in *" HAND="*) echo "1 $(echo " $V " | sed 's/.* HAND=\([0-9]\).*/\1/')" > auto.txt;; esac
  MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env $V UWP_SHOTS="$W/shots" UWP_SHOT_EVERY=${EVERY:-15} UWP_PANEL=1 UWP_ANGLE_SUFFIX=_new UWP_GPU_SMOOTH=1 timeout $2 app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out-$1.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
    -M pc,usb=off -accel tcg,thread=multi,tb-size=768 -cpu ${CPU:-max,-3dnow,-3dnowext,-la57,-pku} -smp $C -m 2816 -nodefaults -monitor none -serial none -rtc base=localtime \
    -display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720 "${DA[@]}" -netdev user,id=n0,restrict=on -device e1000,netdev=n0,romfile=,addr=0x10 \
    -device virtio-tablet-pci -audiodev none,id=snd0 -device intel-hda -device hda-output,audiodev=snd0 -device virtio-balloon-pci,id=bal0,deflate-on-oom=on,addr=0x11 -no-reboot > runner-$1.txt 2>&1
  R=$?; echo "=== $1 ended after $(( $(date +%s) - S )) s, code $R (124: the time was over)"; tail -2 runner-$1.txt | cut -c1-300
if [ $R != 0 ] && [ $R != 124 ]; then echo "--- the engine itself has ended:"; tail -6 out-$1.txt | cut -c1-700; tail -4 runner-$1.txt | cut -c1-500; echo "---"; fi
  echo "--- what the engine says about Windows:"; grep -a "^Windows: " out-$1.txt | head -40 | cut -c1-1400; echo "---"
  grep -a "Windows\|rror\|time, minute\|busiest\|waited for\|exception\|longest work of the main\|pointer\|^addresses: \|did not exist\|CPUs slept" out-$1.txt | grep -a -v "^Windows: \|as Windows counts" | tail -${LINES_OUT:-40} | cut -c1-1500
  python - "$1" <<'PYEOF'
import glob, sys, io, base64
from PIL import Image
f = sorted(glob.glob("shots/host-*.bmp") + glob.glob("shots/host-*.ppm"), key=lambda x: int(x.split("-")[-1][:-4])); pick = []
for i in sorted(set([len(f) * k // 8 for k in range(1, 8)] + [len(f) - 3, len(f) - 2, len(f) - 1])):
    if 0 <= i < len(f): pick.append(f[i])
for p in pick:
    b = io.BytesIO()
    try: Image.open(p).load()
    except OSError: continue        # not written completely
    Image.open(p).convert("RGB").resize((960, 540)).save(b, "JPEG", quality=50); d = base64.b64encode(b.getvalue()).decode(); n = sys.argv[1] + "-" + p.split("-")[-1][:-4]
    print("XFF 0 SHOT %s %d" % (n, len(d)))
    for i in range(0, len(d), 200): print("XFFSHOT " + d[i:i + 200])
    print("XFF 0 SHOTEND " + n)
PYEOF
  powershell -NoProfile -ExecutionPolicy Bypass -File readlog.ps1 2>&1 | tr -d '\r\0' | cut -c1-300
}
V="$*"; DA=(-drive "file=$D,format=raw,if=ide,index=0")      # DISK=ahci, DISK=nvme: another kind of disk
case " $V " in *" DISK=ahci "*) DA=(-device ich9-ahci,id=ahci -drive "file=$D,format=raw,if=none,id=d0" -device ide-hd,drive=d0,bus=ahci.0,bootindex=0);; *" DISK=nvme "*) DA=(-drive "file=$D,format=raw,if=none,id=d0" -device nvme,drive=d0,serial=VM1,bootindex=0);; esac
start $N-setup 3600; start $N-two 3600; start $N $T
