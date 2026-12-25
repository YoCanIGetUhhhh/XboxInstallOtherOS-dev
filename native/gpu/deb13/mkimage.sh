#!/bin/bash
# mkimage.sh : makes a disk with Debian 13, XFCE and Firefox ESR, like the one on the Xbox. Runs in the container debian:trixie; /w is this folder's repository.
# Writes /w/out/disk.img.zst, vmlinuz, initrd.img
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -q; apt-get install -y -q mmdebstrap e2fsprogs zstd cpio > /dev/null
P=linux-image-amd64,systemd-sysv,udev,dbus,dbus-x11,dbus-user-session,libpam-systemd,xserver-xorg,xfce4,xfce4-terminal,lightdm,lightdm-gtk-greeter,firefox-esr,mesa-utils,libgl1-mesa-dri,xdotool,imagemagick,x11-xserver-utils,x11-utils,pipewire-audio,wireplumber,network-manager,at-spi2-core,fonts-dejavu,ca-certificates,procps,kmod,iproute2,polkitd,sudo,curl,wine,wine64,wine32:i386,libgl1:i386,libglx-mesa0:i386,libgl1-mesa-dri:i386,libegl1:i386
mmdebstrap --mode=root --variant=apt --architectures=amd64,i386 --components=main,non-free-firmware --aptopt='Apt::Install-Recommends "true"' --include=$P trixie /r http://deb.debian.org/debian
echo xbox > /r/etc/hostname; printf '127.0.0.1 localhost\n127.0.1.1 xbox\n' > /r/etc/hosts
echo '/dev/vda / ext4 errors=remount-ro 0 1' > /r/etc/fstab
chroot /r useradd -m -s /bin/bash -G audio,video,dialout,sudo,render,plugdev user
chroot /r passwd -d user
mkdir -p /r/etc/lightdm/lightdm.conf.d; printf '[Seat:*]\nautologin-user=user\nautologin-session=xfce\nautologin-user-timeout=0\n' > /r/etc/lightdm/lightdm.conf.d/50-auto.conf
for t in apt-daily.timer apt-daily-upgrade.timer man-db.timer e2scrub_all.timer fstrim.timer dpkg-db-backup.timer logrotate.timer; do ln -sf /dev/null /r/etc/systemd/system/$t; done
mkdir -p /r/opt/xff /r/home/user/.config/autostart; cp /w/native/gpu/deb13/xff.sh /w/native/gpu/xff/page.html /w/native/gpu/xff/vp9.webm /w/native/gpu/xff/user.js /r/opt/xff/; chmod 755 /r/opt/xff/xff.sh
printf '[Desktop Entry]\nType=Application\nName=xff\nExec=/opt/xff/xff.sh\n' > /r/home/user/.config/autostart/xff.desktop
echo "user ALL=(ALL) NOPASSWD: ALL" > /r/etc/sudoers.d/user
chroot /r chown -R user:user /home/user
# Wine's folder is made here, that takes long inside QEMU
mount -t proc proc /r/proc; mount --bind /dev /r/dev; mount -t tmpfs tmpfs /r/tmp
chroot /r su user -c "cd; export WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d'; timeout 300 wine wineboot -i; wineserver -w; ls -la .wine/drive_c/windows | head -20; du -sh .wine" 2>&1 | tail -25; sleep 2; umount /r/tmp /r/dev /r/proc
chroot /r dpkg-query -W -f '${Package} ${Version}\n' firefox-esr libgl1-mesa-dri xserver-xorg-core xfwm4 linux-image-amd64 libgtk-3-0t64 wine | tee /w/out/versions.txt
cp /r/boot/vmlinuz-* /w/out/vmlinuz; cp /r/boot/initrd.img-* /w/out/initrd.img
rm -rf /r/var/cache/apt/archives/*.deb /r/var/lib/apt/lists/*; du -sh /r
rm -f /w/out/disk.img; mke2fs -q -t ext4 -d /r /w/out/disk.img 7G
zstd -q -T0 -5 --rm /w/out/disk.img -o /w/out/disk.img.zst; ls -la /w/out
