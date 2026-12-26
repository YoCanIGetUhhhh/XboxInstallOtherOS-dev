#!/bin/bash
# The desktop of deb13.yml on an engine of the app's package, on Windows.
# Usage, in a folder with app/, gpu_runner.exe, vmlinuz, initrd.img, disk.img:  desktest.sh <engine> <ANGLE suffix or "-"> <smooth: 1 or 0> "<VAR=value ...>" "<kernel arguments>"
E=$1; S=$2; [ "$S" = "-" ] && S=; M=$3; V=$4; A=$5
CPU=max,-la57,-pku; [ "$E" = turbo -o "$E" = quick ] && CPU=max,-la57,-pku,-3dnow,-3dnowext
cp -f gpu_runner.exe app/; rm -rf out.txt serial.txt runner.txt prof.txt shots; mkdir shots; LOGL=
W=$(cygpath -m "$PWD"); for x in $V; do case $x in LOGL=*) LOGL=${x#LOGL=};; esac; done
VGA="-display egl-headless,gl=es -device virtio-vga-gl,edid=on,xres=1280,yres=720"; case " $V " in *" PLAIN=1 "*) VGA="-display none -vga std";; *" PLAIN=2 "*) VGA="-display none -device virtio-vga,edid=on,xres=1280,yres=720";; esac
# SND=1: with the sound card; what the Xbox would play goes to sound.wav.  SND=2: with XAudio2 (there is no loudspeaker here)
AUD=; rm -f sound.wav; case " $V " in *" SND="*) AUD="-audiodev xaudio2,id=snd0 -device intel-hda -device hda-output,audiodev=snd0";; esac; case " $V " in *" SND=1 "*) V="$V UWP_SOUND_FILE=$W/sound.wav";; esac
# the guest finds the videos at http://10.0.2.2:8000/, what it sends back comes at the end (POST)
rm -f posted.txt; python "$(dirname "$0")/mint/serve.py" "$(cygpath -m "$(dirname "$0")/video")" "$W" > /dev/null 2>&1 & WEB=$!
# OS=mint: the disk of mintdesk.yml in place of the one with Debian.  XRES=1920x1080: size of the screen
D=.; case " $V " in *" OS=mint "*) D=mint;; esac; case " $V " in *" XRES="*) K=${V#*XRES=}; K=${K%% *}; VGA=${VGA/xres=1280,yres=720/xres=${K%x*},yres=${K#*x}};; esac
# KILL=45: after 45 seconds the desktop is started again like with Ctrl + Alt + Shift + K in the app
# SCR=fs.txt: keys and clicks from scripts/fs.txt
case " $V " in *" SCR="*) K=${V#*SCR=}; V="$V UWP_SCRIPT=$(cygpath -m "$(dirname "$0")")/scripts/${K%% *}";; esac
# SC=1: compiled shaders are kept for the next test, like in the app
case " $V " in *" SC="*) mkdir -p sc; V="$V UWP_SHADER_CACHE=$W/sc"; echo "shader cache: $(ls sc | wc -l) files";; esac
# MEM=2816 TBS=768: memory of Linux, and for translated code
MEM=3072; TBS=512; for x in $V; do case $x in MEM=*) MEM=${x#MEM=};; TBS=*) TBS=${x#TBS=};; esac; done
# SMB=smb-both.txt: settings for Linux in the SMBIOS tables, as the app hands them over
SM=; for x in $V; do case $x in SMB=*) SM="-smbios type=11,value=$(tr -d '\r\n' < "$(dirname "$0")/mint/${x#SMB=}")";; esac; done
# PROF=1: a profile of the virtual CPUs (only with a quick engine that has native/enginetest/prof.py)
rm -f prof.bin marks.txt kallsyms maps-*; case " $V " in *" PROF=1 "*) V="$V UWP_PROF=$W/prof.bin"; A="$A prof=1 nokaslr norandmaps";; esac
# TRACE=1: which blocks run in each half second (only with a quick engine that has native/enginetest/trace.py; TBS=1900 for this)
rm -f trace.bin; case " $V " in *" TRACE=1 "*) V="$V UWP_TRACE=$W/trace.bin"; A="$A prof=1";; esac
# VALVE=1: the device of the memory safety valve, as in the app
VALVE=; case " $V " in *" VALVE="*) VALVE="-device virtio-balloon-pci,id=bal0,deflate-on-oom=on,addr=0x11"; V="$V UWP_MEM_LIMIT=5120 UWP_JOB_MB=5120";; esac
# RST=1: Linux may restart
NB=-no-reboot; case " $V " in *" RST="*) NB=;; esac
MONI=none; case " $V " in *" KILL="*) K=${V#*KILL=}; K=${K%% *}; MONI=tcp:127.0.0.1:4446,server=on,wait=off; python -c "import socket,time; time.sleep($K); s=socket.create_connection(('127.0.0.1',4446)); time.sleep(1); s.recv(4096); s.sendall(b'sendkey alt-sysrq-k\n'); time.sleep(3)" & ;; esac
echo "=== Firefox: desktop, engine $E, ANGLE '${S:-old}', smooth $M, $V, $A"
case " $V " in *" LIMIT="*) LIMIT=${V#*LIMIT=}; LIMIT=${LIMIT%% *};; esac; T0=$SECONDS; MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL="*" env $V UWP_SHOTS="$W/shots" UWP_MOUSE=1 UWP_GLPROF="$W/prof.txt" UWP_ANGLE_SUFFIX=$S UWP_GPU_SMOOTH=$M UWP_GPU_TIMING=1 timeout ${LIMIT:-600} app/gpu_runner.exe "$W/app/qemu_$E.dll" "$W/out.txt" qemu-system-x86_64 -L "$W/app/pc-bios" \
  -M pc,usb=off $SM -accel tcg,thread=multi,tb-size=$TBS -cpu $CPU -smp 3 -m $MEM -nodefaults -monitor $MONI -serial "file:$W/serial.txt" \
  $VGA -kernel $D/vmlinuz -initrd $D/initrd.img \
  -drive "file=$W/$D/disk.img,format=raw,if=none,id=hd0,snapshot=on" -device virtio-blk-pci,drive=hd0 -netdev user,id=n0 -device virtio-net-pci,netdev=n0,romfile= $VALVE -device virtio-tablet-pci $AUD \
  -append "root=/dev/vda rw console=ttyS0 console=tty0 ${LOGL:-loglevel=4} systemd.show_status=0 systemd.mask=serial-getty@ttyS0.service systemd.condition_needs_update=0 systemd.mask=fwupd-refresh.service panic=-1 $A" $NB > runner.txt 2>&1
echo "exit $?, $((SECONDS - T0)) s"; kill $WEB; [ -f posted.txt ] && tr -d "\r" < posted.txt | sed "s/^/POST /"
[ -f sound.wav ] && python "$(dirname "$0")/wav.py" sound.wav 5
echo "--- video decoders:"; grep -a "video" out.txt | head -20
grep -a "^XFF\|Power down" serial.txt | tr -d '\r'
grep -aq "XFF.* END" serial.txt || { echo "--- runner:"; tail -n 15 runner.txt; echo "--- guest:"; tail -c 6000 serial.txt; }
python - <<'PY'
import glob, base64, io, os
from PIL import Image
for f in sorted(glob.glob("shots/*.bmp")):
    im = Image.open(f).convert("RGB"); im = im.resize((im.width // 2, im.height // 2)); b = io.BytesIO(); im.save(b, "JPEG", quality=55); d = base64.b64encode(b.getvalue()).decode()
    n = os.path.basename(f)[:-4]; print("XFF 0 SHOT %s %d" % (n, len(d)))
    for i in range(0, len(d), 200): print("XFFSHOT " + d[i:i + 200])
    print("XFF 0 SHOTEND " + n)
PY
[ -f prof.bin ] && { ls -l prof.bin marks.txt kallsyms maps-* | head -40; python "$(dirname "$0")/prof_report.py" prof.bin "app/qemu_$E.dll" .; }
[ -f trace.bin ] && { ls -l trace.bin marks.txt; python -m pip install -q numpy; python "$(dirname "$0")/trace_sim.py" trace.bin marks.txt; }
echo "--- runner:"; grep -a "panel\|window\|crash\|rror" runner.txt | head; grep -a "^heap" runner.txt
echo "--- engine:"; grep -av "Supports readback\|gputime" out.txt | sort | uniq -c | sort -rn | head -n 90 | cut -c1-600; grep -a gputime out.txt | tail -n 40
echo "--- graphics calls:"; cut -c1-700 prof.txt | head -n 500
for f in shots/shader-*.txt; do [ -e "$f" ] && { echo "SHADERFILE $f"; gzip -9c "$f" | base64 -w 1000 | sed 's/^/SHADER64 /'; }; done
true
