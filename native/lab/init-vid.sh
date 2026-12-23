#!/busybox sh
/busybox mkdir -p /proc /sys /dev /tmp /bin; /busybox --install -s /bin
export PATH=/bin
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t devtmpfs dev /dev 2>/dev/null; mount -t tmpfs tmp /tmp
exec > /dev/console 2>&1
T=$(sed -n 's/.*vthreads=\([0-9]*\).*/\1/p' /proc/cmdline); [ -n "$T" ] || T=1
R=$(sed -n 's/.*vruns=\([0-9]*\).*/\1/p' /proc/cmdline); [ -n "$R" ] || R=2
for f in /*.mp4 /*.webm /*.mkv; do [ -f $f ] || continue; for i in $(seq $R); do
echo "VID $f run $i $(/ffmpeg -hide_banner -benchmark -threads $T -i $f -f null - 2>&1 | tr '\r' '\n' | grep -a 'bench: utime')"
done; done
echo VID-END
poweroff -f
