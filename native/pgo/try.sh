#!/bin/bash
# try.sh : starts the instrumented engine of train.yml (folder keep) several times and reports crashes
set +e
cd keep; BIOS=$(cygpath -m "$PWD/pc-bios"); DLL=$(cygpath -m "$PWD/qemu.dll"); wc -l syms.txt
gcc -O2 -static -o crash_runner.exe ../native/pgo/crash_runner.c
powershell -Command "Get-CimInstance Win32_Processor | Format-List Name,NumberOfCores,NumberOfLogicalProcessors" | tr -d '\r' | grep .
args=(qemu-system-x86_64 -L "$BIOS" -M pc,usb=off,hpet=off -accel tcg,thread=multi,tb-size=512 -cpu max,-la57,-pku,-3dnow,-3dnowext -m 1536 -nodefaults -display none -monitor none -serial file:train-serial.txt -kernel vmlinuz -initrd initrd.gz -append "console=ttyS0 rdinit=/init quiet panic=-1" -no-reboot)
go() {   # name, seconds, smp, variables...
  n=$1; t=$2; p=$3; shift 3; rm -f train-serial.txt out.txt
  echo "=== $n (smp $p, $*)"; t0=$SECONDS
  env "$@" timeout $t ./crash_runner.exe "$DLL" out.txt "${args[@]}" -smp $p > crash.txt 2>&1
  echo "exit code $? after $((SECONDS - t0)) s"; grep -a "BENCH" train-serial.txt | tr '\r\n' '  ' | cut -c1-400; echo; tail -n 12 out.txt; python ../native/pgo/crash_names.py crash.txt syms.txt | head -90
}
T=${T:-100}
go normal $T 4 A=1
go again $T 4 A=1
go "without direct translation" $T 4 UWP_DIRECT=0
go "without the statistic" $T 4 UWP_TIMES=0
go "without MWAIT" $T 4 UWP_MWAIT=0
go "without the memory table" $T 4 UWP_FLAT=0
go "without all of these" $T 4 UWP_FLAT=0 UWP_MWAIT=0 UWP_TIMES=0 UWP_DIRECT=0
go "one processor" $T 1 A=1
UWP_FLAT=0 timeout 600 gdb -q -batch -ex "set pagination off" -ex "set print thread-events off" -ex run -ex "bt 20" -ex "info registers" -ex "x/20i \$pc-40" -ex "thread apply all bt 8" --args ./pgo_runner.exe "$DLL" out-gdb.txt "${args[@]}" -smp 4 2>&1 | grep -v "^\[New Thread\|^\[Thread .* exited" | tail -n 150
exit 0
