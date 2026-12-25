#!/bin/bash
# mk.sh FILE.zst OUT : takes the disk of the installed Mint (kept by mint.yml) and makes a test disk that starts like the one of deb13:
# one file system without partitions, kernel and initrd beside it, the desktop starts by itself and runs /opt/xff/xff.sh.  Runs as root on Linux.
set -e
SRC=$1; OUT=$2; HERE=$(cd "$(dirname "$0")" && pwd); W=$(dirname "$SRC"); mkdir -p "$OUT"; df -h "$W" "$OUT" | cat
python3 - "$SRC" "$W/disk.raw" <<'PY'
import sys, zstandard
n = 0; zero = bytes(1 << 20)
with open(sys.argv[1], "rb") as f, open(sys.argv[2], "wb") as o:
    r = zstandard.ZstdDecompressor().stream_reader(f, read_size=1 << 22)
    while True:
        b = r.read(1 << 20)
        if not b: break
        if b != zero[:len(b)]: o.seek(n); o.write(b)
        n += len(b)
    o.truncate(n)
PY
rm -f "$SRC"; L=$(losetup -fP --show "$W/disk.raw"); partprobe "$L"; udevadm settle; sleep 2; fdisk -l "$L"; P=; for x in "$L"p*; do [ "$(blkid -p -o value -s TYPE "$x")" = ext4 ] && P=$x; done; echo "root is on $P"; e2fsck -fy "$P" > /dev/null || true
mkdir -p /r; mount "$P" /r; . /r/etc/os-release; echo "$PRETTY_NAME"; cat /r/etc/fstab; du -shx /r; ls -la /r/swapfile /r/swap.img 2>/dev/null || true; ls /r/home; U=$(ls /r/home | grep -v lost | head -1); echo "user $U"
echo "--- kernel"; ls /r/boot; C=$(ls /r/boot/config-* | tail -1); grep -E "^CONFIG_(HZ|HZ_[0-9]*|PREEMPT[A-Z_]*|NO_HZ[A-Z_]*|RCU_NOCB[A-Z_]*|RCU_LAZY|SLUB_DEBUG[A-Z_]*|INIT_ON[A-Z_]*|FTRACE|FUNCTION_TRACER|DYNAMIC_FTRACE|UBSAN[A-Z_]*|KFENCE[A-Z_]*|KFENCE_SAMPLE_INTERVAL|FRAME_POINTER|UNWINDER[A-Z_]*|LOCK_STAT|SCHED_DEBUG|SCHED_CLASS_EXT|HARDENED_USERCOPY|RANDOMIZE_KSTACK[A-Z_]*|ZERO_CALL_USED_REGS|CC_OPTIMIZE[A-Z_]*|GCC_PLUGIN[A-Z_]*|CFI[A-Z_]*|X86_KERNEL_IBT|MITIGATION[A-Z_]*|TRANSPARENT_HUGEPAGE[A-Z_]*|AUDIT|SECURITY_APPARMOR|DEFAULT_SECURITY[A-Z_]*|LSM)=" "$C" | tr '\n' ' '; echo
echo "--- started at boot"; ls /r/etc/systemd/system/*.wants /r/usr/lib/systemd/system/*.wants 2>/dev/null | grep -v "^/\|^$" | sort -u | tr '\n' ' '; echo; echo "--- started with the desktop"; ls /r/etc/xdg/autostart /r/home/$U/.config/autostart 2>/dev/null | tr '\n' ' '; echo; echo "--- kernel command line"; grep CMDLINE /r/etc/default/grub /r/etc/default/grub.d/* 2>/dev/null || true
mount -t proc proc /r/proc; mount --bind /dev /r/dev; mount --bind /dev/pts /r/dev/pts; mount -t sysfs sysfs /r/sys; mount -t tmpfs tmpfs /r/tmp; mv /r/etc/resolv.conf /r/etc/resolv.keep 2>/dev/null || true; cat /etc/resolv.conf > /r/etc/resolv.conf
chroot /r bash -c "export DEBIAN_FRONTEND=noninteractive; apt-get update -q 2>&1 | tail -2; apt-get install -y -q --no-install-recommends xdotool imagemagick curl mesa-utils x11-utils mint-meta-codecs 2>&1 | tail -3; dpkg-query -W -f '\${Package} \${Version}\n' firefox libgl1-mesa-dri mesa-va-drivers xserver-xorg-core xfwm4 xfdesktop4 linux-image-generic libgtk-3-0t64 wine pipewire wireplumber libc6 systemd ffmpeg libavcodec-extra 2>/dev/null" | tee "$OUT/versions.txt"
sed -i '\| /boot/efi |d' /r/etc/fstab; cat /r/etc/fstab       # that partition is not on this disk
rm -f /r/etc/resolv.conf; mv /r/etc/resolv.keep /r/etc/resolv.conf 2>/dev/null || true
mkdir -p /r/etc/lightdm/lightdm.conf.d; printf '[Seat:*]\nautologin-user=%s\nautologin-session=xfce\nautologin-user-timeout=0\n' "$U" > /r/etc/lightdm/lightdm.conf.d/99-auto.conf; chroot /r bash -c "getent group nopasswdlogin > /dev/null && gpasswd -a $U nopasswdlogin; true"
for t in apt-daily.timer apt-daily-upgrade.timer man-db.timer e2scrub_all.timer fstrim.timer dpkg-db-backup.timer logrotate.timer; do ln -sf /dev/null /r/etc/systemd/system/$t; done
mkdir -p /r/opt/xff /r/home/$U/.config/autostart; cp "$HERE/../deb13/xff.sh" "$HERE/../xff/page.html" "$HERE/../xff/vp9.webm" "$HERE/../xff/user.js" /r/opt/xff/; chmod 755 /r/opt/xff/xff.sh; printf '[Desktop Entry]\nType=Application\nName=xff\nExec=/opt/xff/xff.sh\n' > /r/home/$U/.config/autostart/xff.desktop
ln -sf /usr/bin/firefox /r/usr/local/bin/firefox-esr      # the name in xff.sh
echo "$U ALL=(ALL) NOPASSWD: ALL" > /r/etc/sudoers.d/99-test; chmod 440 /r/etc/sudoers.d/99-test; chroot /r chown -R $U:$U /home/$U/.config; ls -la /r/home/$U; ls /r/home/$U/.wine 2>/dev/null | head -3 || true
rm -rf /r/var/cache/apt/archives/*.deb /r/var/lib/apt/lists/*; K=$(ls -t /r/boot/vmlinuz-* | head -1); cp "$K" "$OUT/vmlinuz"; cp "${K/vmlinuz/initrd.img}" "$OUT/initrd.img"
umount /r/tmp /r/sys /r/dev/pts /r/dev /r/proc; umount /r; e2fsck -fy "$P" > /dev/null || true; resize2fs -M "$P" 2>&1 | tail -1
B=$(dumpe2fs -h "$P" 2>/dev/null | awk '/^Block count/{print $3}'); S=$(dumpe2fs -h "$P" 2>/dev/null | awk '/^Block size/{print $3}'); echo "file system: $((B * S / 1048576)) MB"
dd if="$P" of="$OUT/disk.img" bs=4M count=$(( (B * S + 4194303) / 4194304 )) conv=sparse status=none; losetup -d "$L"; rm -f "$W/disk.raw"; truncate -s $((B * S + 4 * 1073741824)) "$OUT/disk.img"; resize2fs "$OUT/disk.img" 2>&1 | tail -1; e2fsck -fn "$OUT/disk.img" | tail -1
zstd -q -T0 -5 --rm "$OUT/disk.img" -o "$OUT/disk.img.zst"; chmod -R a+rX "$OUT"; ls -la "$OUT"
