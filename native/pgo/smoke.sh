#!/bin/bash
# Smoke test of the finished qemu.dll on the build machine: boots the small test Linux with the same devices the
# Xbox app uses in "Auto" screen mode (where QEMU 11.2 crashed on the Xbox), under gdb, so a crash shows the exact
# function. Variant A has the app's XAudio2 sound; if A fails, B (no sound device) and C (sound card, silent backend)
# narrow it down. Usage (repository root, after pgo-tools exist): bash native/pgo/smoke.sh <engine label>
set -u
L=$1
R=$(cygpath -m "$PWD")
DLL="$R/qemu-src/build/qemu.dll"; BIOS="$R/qemu-src/pc-bios"
OUT="$R/smoke-$L.txt"; : > "$OUT"
cd pgo-tools
dd if=/dev/zero of=smoke.img bs=1M count=64 2>/dev/null
result=FAIL
run() {   # $1 = variant, rest = sound arguments
    local v=$1; shift
    rm -f smoke-serial.txt smoke-out.txt gdb.txt
    echo "=== engine $L, variant $v ($*)" >> "$OUT"
    local t0=$(date +%s)
    timeout 900 gdb -q -batch -ex "set pagination off" -ex "set print thread-events off" -ex run -ex "bt 25" -ex "info registers rip" \
        --args ./pgo_runner.exe "$DLL" "$R/pgo-tools/smoke-out.txt" qemu-system-x86_64 -L "$BIOS" -M pc,usb=off,hpet=off \
        -accel tcg,thread=multi,tb-size=512 -cpu max,-erms,-fsrm,-fsrs,-fzrm,-fsrc,-la57,-pku -smp 3 -m 1536 -nodefaults -monitor none -serial file:smoke-serial.txt \
        -display none -device VGA,edid=on,xres=1280,yres=720 \
        -drive file=smoke.img,format=raw,if=none,id=hd0,cache=writeback -object iothread,id=io0 \
        -device virtio-blk-pci,drive=hd0,serial=VM1,iothread=io0 -netdev user,id=n0 -device virtio-net-pci,netdev=n0,romfile=,addr=0x10 \
        -device virtio-tablet-pci "$@" -kernel vmlinuz -initrd initrd.gz -append "console=ttyS0 rdinit=/init quiet panic=-1" -no-reboot \
        > gdb.txt 2>&1
    local secs=$(( $(date +%s) - t0 ))
    if grep -aq "BENCH-END" smoke-serial.txt 2>/dev/null; then
        echo "RESULT: PASS - Linux booted and ran its tests in ${secs}s" >> "$OUT"; result=PASS
        grep -a "^BENCH " smoke-serial.txt | tr '\n' ' ' >> "$OUT"; echo >> "$OUT"
    else
        echo "RESULT: FAIL after ${secs}s" >> "$OUT"
        echo "--- QEMU's own messages:" >> "$OUT"; tail -n 25 smoke-out.txt >> "$OUT" 2>/dev/null
        echo "--- end of the test Linux's screen:" >> "$OUT"; tail -c 1500 smoke-serial.txt >> "$OUT" 2>/dev/null; echo >> "$OUT"
        echo "--- debugger (crash location):" >> "$OUT"; grep -a -v "^\[New Thread\|^\[Thread .* exited\|^warning: \(Could not\|Error\)" gdb.txt | tail -n 45 >> "$OUT"
    fi
    echo >> "$OUT"
}
run A-xaudio2 -audiodev xaudio2,id=snd0 -device intel-hda -device hda-output,audiodev=snd0
if [ "$result" = FAIL ]; then
    run B-no-sound
    run C-sound-card-silent -audiodev none,id=snd0 -device intel-hda -device hda-output,audiodev=snd0
fi
cat "$OUT"
{ echo "### Smoke test: engine $L"; echo '```'; cat "$OUT"; echo '```'; } >> "$GITHUB_STEP_SUMMARY"
exit 0
