# The last picture of all: does it get to the screen if the screen was busy (UWP_BUSY)?  Pictures: screen-NNN is what the window on Windows shows.  Read by xff.sh.
for k in 1 2 3; do
  say "terminal $k"; (timeout 16 xfce4-terminal --disable-server -T "RUN $k" --geometry 50x${k}4+200+100 -x sh -c 'for i in $(seq 11); do date; sleep 0.13; done; echo "THIS IS THE LAST LINE"; sleep 30' > /dev/null 2>&1 &)
  sleep 20
done
