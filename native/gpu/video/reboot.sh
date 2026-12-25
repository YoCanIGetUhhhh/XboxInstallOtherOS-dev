# Linux restarts itself twice, each time the desktop and OpenGL have to work again. Read by xff.sh; needs RST=1 (no "-no-reboot").
M=/home/user/.restarted; n=$(cat $M 2>/dev/null || echo 0)
say "start number $n"; glxinfo -B 2>&1 | grep -i "renderer string\|version string" | sed "s/^/XFF start $n glx: /"
timeout 14 glxgears > /tmp/gears.txt 2>&1; grep -a "frames" /tmp/gears.txt | tail -1 | sed "s/^/XFF start $n gears: /"
shot start$n; sudo -n dmesg 2>/dev/null | grep -i "virtio_gpu\|segfault\|\*ERROR\|I/O error" | tail -6 | sed "s/^/XFF start $n dmesg: /"
if [ "$n" -lt 2 ]; then echo $((n + 1)) > $M; sync; say "restart now"; sudo -n systemctl reboot; sleep 150; say "it did NOT restart"; fi
