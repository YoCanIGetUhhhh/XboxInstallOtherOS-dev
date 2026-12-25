# The size of the screen changes like games do it, then a program in full screen ends: the picture on the Xbox has to follow.
# The runner takes pictures of what the Xbox would show every few seconds.  Read by xff.sh.
xrandr 2>&1 | head -4 | sed 's/^/XFF xrandr /'
for m in 1920x1080 1280x720 800x600 1280x720 1024x768 1920x1080 1280x720; do
  xrandr -s $m 2>&1 | head -2 | sed 's/^/XFF /'; say "mode $m: $(xrandr 2>/dev/null | grep -o "current [0-9]* x [0-9]*")"
  (timeout 7 xmessage -center "SIZE $m" > /dev/null 2>&1 || timeout 7 xfce4-terminal --geometry 40x5 -T "SIZE $m" > /dev/null 2>&1) & sleep 8
done
say "end of modes"; sleep 3
