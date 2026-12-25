# Linux restarts itself twice, each time the desktop and OpenGL have to work again. Read by xff.sh; needs RST=1 (no "-no-reboot").
M=/home/user/.restarted; RN=$(cat $M 2>/dev/null || echo 0)
say "start number $RN"; glxinfo -B 2>&1 | grep -i "renderer string\|version string" | sed "s/^/XFF start $RN glx: /"
timeout 14 glxgears > /tmp/gears.txt 2>&1; grep -a "frames" /tmp/gears.txt | tail -1 | sed "s/^/XFF start $RN gears: /"
shot start$RN; sudo -n dmesg 2>/dev/null | grep -i "virtio_gpu\|segfault\|\*ERROR\|I/O error" | tail -6 | sed "s/^/XFF start $RN dmesg: /"
if [ "$RN" -lt 2 ]; then echo $((RN + 1)) > $M; sync; say "restart now"; sudo -n systemctl reboot; sleep 150; say "it did NOT restart"; fi
