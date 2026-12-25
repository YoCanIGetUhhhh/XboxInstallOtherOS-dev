#!/bin/bash
# hw.sh name : where the cycles go, on a machine with hardware counters. After lab.sh (uses its programs and files).
cd lab-work; n=$1; tb=1000
run() { # perf arguments...
  timeout 900 "$@" bin/$n -L src/pc-bios -accel tcg,thread=multi,tb-size=$tb -M pc,usb=off -cpu max,-la57,-pku,-3dnow,-3dnowext -smp 1 -m 2560 -nodefaults -kernel vmlinuz -initrd small.cpio \
  -drive file=ff.cpio,format=raw,if=virtio,readonly=on,file.locking=off -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 ffruns=4" -display none -monitor none -serial null -no-reboot > /dev/null 2>&1; }
export UWP_TB_STORE=$PWD/hw-$n.store; run env
echo "=== $n: top level"; run perf stat -o hw1.txt -M TopdownL1; grep -a "%\|slots" hw1.txt | cut -c1-120; run perf stat -o hw2.txt -M TopdownL2; grep -a "%" hw2.txt | cut -c1-120
E="cycles instructions branch-misses L1-icache-load-misses iTLB-load-misses L1-dcache-load-misses dTLB-load-misses cpu/event=0x80,umask=0x4,name=icache_stall/ cpu/event=0x24,umask=0x24,name=l2_code_miss/ cpu/event=0x24,umask=0x21,name=l2_data_miss/ cpu/event=0xad,umask=0x80,name=resteer/ cpu/event=0x9c,umask=0x1,name=fe_bubbles/ cpu/event=0xa3,umask=0x5,cmask=0x5,name=stall_l2miss/ cpu/event=0xa3,umask=0xc,cmask=0xc,name=stall_l1dmiss/ cpu/event=0x60,umask=0x1,name=baclears/ cpu/event=0x47,umask=0x9,cmask=0x9,name=stall_l3miss/ cpu/event=0x03,umask=0x82,name=store_fwd_block/ cpu/event=0xc5,umask=0x11,name=misp_cond_taken/ cpu/event=0xc5,umask=0x80,name=misp_indirect/ cpu/event=0xc5,umask=0x8,name=misp_ret/"
echo "=== $n: share of each event in generated code, in the emulator, in the kernel; millions of events in total"
for e in $E; do
  perf stat -e $e true > /dev/null 2>&1 || { echo "$e: not there"; continue; }
  run perf record -q -e $e -F 1500 -o hw.data
  perf script -i hw.data -F period,ip,dso 2>/dev/null | awk -v e=$e '{p=$1; d=$NF; t+=p; if (d ~ /anon|unknown|perf-[0-9]+\.map/) j+=p; else if (d ~ /kernel|kallsyms/) k+=p; else q+=p} END {if (t) printf "%-52s generated code %5.1f %%  emulator %5.1f %%  kernel %5.1f %%  total %10.1f\n", e, 100*j/t, 100*q/t, 100*k/t, t/1e6}'
done
