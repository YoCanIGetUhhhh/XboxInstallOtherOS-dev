#!/bin/bash
# Speed lab, see .github/workflows/lab.yml. CPU seconds of the emulator are the measure (user + system), and the guest's own times.
set -e
R=$PWD; W=$R/lab-work; mkdir -p $W/bin; cd $W
V=$R/native/lab/variants.txt; eval "$(grep '^rounds=' $V)"
git clone -q --depth 1 --branch v10.0.0 https://github.com/qemu/qemu.git src
export PATH=/usr/lib/ccache:$PATH CCACHE_MAXSIZE=2G CCACHE_NOHASHDIR=1
mkdir -p $W/b; (cd b && ../src/configure --target-list=x86_64-softmmu --without-default-features --enable-tcg --disable-werror --disable-docs --extra-cflags="-O3 -g0 -march=znver2 -mtune=znver2" > ../configure.log 2>&1) || { tail -30 configure.log; exit 1; }
names=()
while IFS='|' read -r name steps set; do
  name=$(echo $name); case "$name" in ""|\#*|rounds=*|hw=*|prof=*) continue;; esac
  names+=("$name"); echo "$set" > $W/bin/$name.set
  case "$(echo $steps)" in =*) ln -sf "$(echo $steps | cut -c2-)" $W/bin/$name; continue;; esac
  (cd src && git checkout -q . && git clean -fdq)
  python3 $R/native/patch_qemu_gpu.py src > /dev/null; python3 $R/native/patch_qemu_mainloop.py src > /dev/null
  for s in $steps; do f=$R/native/tcg/$s.py; [ -f $f ] || f=$R/native/lab/$s.py; python3 $f src > step.log 2>&1 || { echo "step $s failed"; tail -5 step.log; exit 1; }; done
  (cd b && ninja qemu-system-x86_64 > ../build.log 2>&1) || { grep -a "error" build.log | head; exit 1; }
  cp b/qemu-system-x86_64 bin/$name; echo "built $name: $(stat -c %s bin/$name) bytes"
done < $V
U=http://archive.ubuntu.com/ubuntu; P=$R/native/pgo
python3 $P/make_deb_initrd.py ff.cpio $P/init-ff.sh $U focal,focal-updates main,universe firefox,busybox-static,fontconfig,fonts-dejavu-core,libc-bin $P/ff.html=ff.html | tail -1
python3 $P/make_deb_initrd.py small.cpio $P/init-small.sh $U focal main busybox-static | tail -1
python3 $P/get_kernel.py vmlinuz $U noble-updates
# video decoding: ffmpeg from the package imageio-ffmpeg, and three clips of 10 seconds
sudo sysctl -q -w vm.max_map_count=3000000
python3 -m pip download -q --no-deps imageio-ffmpeg==0.7.0 -d whl && (cd whl && unzip -q -o *.whl) && mkdir -p vid/dev && cp whl/imageio_ffmpeg/binaries/ffmpeg-linux* vid/ffmpeg && chmod 755 vid/ffmpeg &&
  cp $R/native/lab/init-vid.sh vid/init && chmod 755 vid/init && cp /usr/bin/busybox vid/ && cp $R/native/lab/clips/* vid/ && (sudo mknod vid/dev/console c 5 1 || true) && (cd vid && find . | cpio -o -H newc --quiet) > vid.cpio
ls -l vid.cpio; uname -r
cat > one.sh <<'EOS'
#!/bin/bash
# one.sh name round
n=$1; r=$2; smp=$SMP; cpu=max,-la57,-pku,-3dnow,-3dnowext; store=; tb=512
vsmp=1; vthr=1; kargs=
for x in $(cat bin/$n.set); do case $x in store=1) store=$PWD/$n.store;; kargs=*) kargs=${x#kargs=};; vthr=*) vthr=${x#vthr=}; vsmp=;; pin=*) export LAB_PIN=$(python3 ../native/lab/pinorder.py ${x#pin=});; smp=*) smp=${x#smp=};; cpu=*) cpu=${x#cpu=};; tb=*) tb=${x#tb=};; *) export "$x";; esac; done
[ -n "$store" ] && export UWP_TB_STORE=$store
echo ${THP:-madvise} | sudo tee /sys/kernel/mm/transparent_hugepage/enabled > /dev/null    # never: 4 KB pages only, as on Windows
PERF=; [ -n "$HWC" ] && PERF="perf stat -x, -o stat.$n -e $HWC"
/usr/bin/time -o time.$n -f "%U %S %e" $PERF timeout 900 bin/$n -L src/pc-bios -accel tcg,thread=multi,tb-size=$tb -M pc,usb=off -cpu $cpu -smp $smp -m 2560 -nodefaults -kernel vmlinuz -initrd small.cpio \
  -drive file=ff.cpio,format=raw,if=virtio,readonly=on,file.locking=off -append "console=ttyS0 rdinit=/init rootfstype=ramfs quiet loglevel=3 panic=-1 ffruns=$FFRUNS $kargs" -display none -monitor none -serial stdio -no-reboot 2>/dev/null | tr -d '\r' > out.$n
if [ $r != fill ]; then
  UWP_TB_STORE= timeout 300 bin/$n -L src/pc-bios -accel tcg,thread=multi,tb-size=$tb -M pc,usb=off -cpu $cpu -smp ${vsmp:-$smp} -m 1500 -nodefaults -kernel vmlinuz -initrd vid.cpio \
    -append "console=ttyS0 quiet loglevel=3 panic=-1 vthreads=$vthr vruns=2" -display none -monitor none -serial stdio -no-reboot 2>/dev/null | tr -d '\r' > vid.$n
  V=$(grep -a "^VID /" vid.$n | if [ $vthr = 1 ]; then sed 's/.*VID .//; s/_.* utime=/ /; s/s stime.*//'; else sed 's/.*VID .//; s/_.* rtime=/ /; s/s *$//'; fi | sort -k2 -n | awk '!($1 in m){m[$1]=$2; o[++k]=$1} END{for(i=1;i<=k;i++) printf "%s %s ", o[i], m[o[i]]}')
fi
[ -n "$HWC" ] && [ $r != fill ] && awk -F, -v n=$n '/^[0-9]/{printf "%s %s %s\n", n, $3, $1}' stat.$n >> hw.txt
t=$(cat time.$n | tail -1); echo "$n $r cpu $(echo $t | awk '{print $1+$2}') sys $(echo $t | awk '{print $2}') wall $(echo $t | awk '{print $3}') $(grep -a "^BENCH ff\|^BENCH boot" out.$n | awk '{print $2,$3}' | tr '\n' ' ') $V sizes $(grep -ao 'size [0-9]*' out.$n | sort -u | tr '\n' ' ')"
EOS
export SMP=$smp FFRUNS=$ffruns
# Some of the machines have hardware counters. Those with a number: ICACHE_DATA.STALLS, L2_RQSTS.CODE_RD_MISS, INT_MISC.CLEAR_RESTEER_CYCLES, IDQ_BUBBLES.CORE, CYCLE_ACTIVITY.STALLS_L2_MISS
E=cycles,instructions,branches,branch-misses,L1-icache-load-misses,iTLB-load-misses,dTLB-load-misses,L1-dcache-load-misses,LLC-load-misses
if perf stat -e cycles,instructions true 2>&1 | grep -q "[0-9] *instructions"; then
  export HWC=$E; perf stat -e cpu/event=0x80,umask=0x4,name=icache_stall/,cpu/event=0x24,umask=0x24,name=l2_code_miss/,cpu/event=0xad,umask=0x80,name=resteer/,cpu/event=0x9c,umask=0x1,name=fe_bubbles/ true > /dev/null 2>&1 &&
  export HWC=$E,cpu/event=0x80,umask=0x4,name=icache_stall/,cpu/event=0x24,umask=0x24,name=l2_code_miss/,cpu/event=0xad,umask=0x80,name=resteer/,cpu/event=0x9c,umask=0x1,name=fe_bubbles/
fi
lscpu -e; echo "counters: $HWC"; : > hw.txt
for n in "${names[@]}"; do grep -q store=1 bin/$n.set && bash one.sh $n fill; done
: > results.txt
for r in $(seq $rounds); do for n in "${names[@]}"; do bash one.sh $n $r | tee -a results.txt; done; done
python3 $R/native/lab/table.py results.txt | tee -a $GITHUB_STEP_SUMMARY
python3 $R/native/lab/hwtable.py hw.txt | tee -a $GITHUB_STEP_SUMMARY
prof=$(grep '^prof=' $V | cut -d= -f2)
[ -n "$prof" ] && bash $R/native/lab/prof.sh $prof
