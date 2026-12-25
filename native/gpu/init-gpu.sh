#!/bin/busybox sh
# Test of the GPU mode: draws through virtio-gpu with Mesa's virgl driver and prints pictures per second
/bin/busybox mkdir -p /proc /sys /dev /tmp /run
/bin/busybox mount -t proc proc /proc; /bin/busybox mount -t sysfs sys /sys; /bin/busybox mount -t devtmpfs dev /dev 2>/dev/null; /bin/busybox mount -t tmpfs tmp /tmp; /bin/busybox mount -t tmpfs run /run
export PATH=/bin:/usr/bin:/sbin:/usr/sbin HOME=/tmp XDG_RUNTIME_DIR=/run
b=/bin/busybox
$b insmod /virtio_dma_buf.ko; $b insmod /virtio-gpu.ko
$b sleep 1
$b dmesg | $b grep -i "virtio_gpu\|virgl\|features" | $b tail -5
arg() { $b sed -n "s/.*\b$1=\([^ ]*\).*/\1/p" /proc/cmdline; }
echo "GPUTEST start $($b cut -d' ' -f1 /proc/uptime)"
run() { n=$1; shift; "$@" > /tmp/o.txt 2>&1; r=$?; }
run info glmark2-es2-drm --off-screen -s 64x64 -b build:duration=0.1; $b grep -i "GL_RENDERER\|GL_VERSION" /tmp/o.txt | $b sed 's/^ */GPUTEST /'
run dxt dxttest; $b sed 's/^/GPUTEST /' /tmp/o.txt | $b head -30
for i in 1 2; do
  run flip kmscube -c 200; echo "GPUTEST flip: $($b grep Rendered /tmp/o.txt | $b tail -1) (exit $r)"
done
S="$(arg scenes)"
for s in $(echo "${S:-build,texture,shading,buffer,terrain}" | $b tr , ' '); do
  run $s glmark2-es2-drm --off-screen -s 1280x720 -b $s:duration=$(arg dur); echo "GPUTEST $s:$($b grep -o 'FPS: .*' /tmp/o.txt | $b head -1) (exit $r)"
  $b grep -i "error\|fail" /tmp/o.txt | $b head -3
done
$b dmesg | $b grep -i "error\|fail\|bug\|oops\|hung" | $b tail -5
echo "GPUTEST-END $($b cut -d' ' -f1 /proc/uptime)"
$b poweroff -f
