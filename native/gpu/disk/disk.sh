# In the guest, read by xff.sh: space that is freed goes back to the host; the host's storage is full for a while
S="sudo -n"; say "disk script"; D=/dev/vdb; E=/dev/vdc; $S modprobe virtio_blk 2>/dev/null; lsblk -D 2>&1 | sed 's/^/XFF lsblk /'
sum() { $S sh -c "echo 3 > /proc/sys/vm/drop_caches"; sha256sum "$1" | cut -c1-16; }
say "mkfs"; $S mkfs.ext4 -q $D 2>&1 | tail -3 | sed 's/^/XFF mkfs /'; $S mkdir -p /mnt/t; $S mount $D /mnt/t && $S chmod 777 /mnt/t; $S sync; sleep 4; say "made"
dd if=/dev/urandom of=/tmp/r bs=1M count=100 2>/dev/null; cp /tmp/r /mnt/t/keep; $S sync; A=$(sum /mnt/t/keep)
for i in 1 2 3 4 5; do cp /tmp/r /mnt/t/a$i; done; $S sync; sleep 4; say "600 MB written"
rm /mnt/t/a?; $S sync; $S fstrim -v /mnt/t 2>&1 | sed 's/^/XFF trim /'; sleep 4; say "500 MB given back"
[ "$A" = "$(sum /mnt/t/keep)" ] && say "the kept file is right" || say "THE KEPT FILE IS WRONG"
say "fill"; T=$(date +%s); for i in $(seq 1 14); do cp /tmp/r /mnt/t/b$i || say "COPY $i FAILED"; done; $S sync; say "1400 MB written in $(($(date +%s) - T)) s"
R=$(sha256sum /tmp/r | cut -c1-16); $S sh -c "echo 3 > /proc/sys/vm/drop_caches"; for i in $(seq 1 14); do [ "$(sha256sum /mnt/t/b$i | cut -c1-16)" = "$R" ] || say "FILE $i IS WRONG"; done; say "all files read"
mount | grep /mnt/t | sed 's/^/XFF /'
$S umount /mnt/t; $S blkdiscard $E 2>&1 | sed 's/^/XFF blkdiscard /'; sleep 4; say "old full-size disk given back"
$S cmp -n 200000000 $E /dev/zero && say "it reads as zeros"
$S blkdiscard -z -o 0 -l 104857600 $D 2>&1 | sed 's/^/XFF zero /'; $S cmp -n 104857600 $D /dev/zero && say "zeros written"
$S dmesg | grep -i "i/o error\|vd[bc]\|ext4" | tail -12 | sed 's/^/XFF dmesg /'
