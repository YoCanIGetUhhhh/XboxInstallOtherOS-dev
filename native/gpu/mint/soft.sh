# like.sh, but Firefox decodes by itself: pictures of three textures
wget -qO- http://10.0.2.2:8000/like.sh | PREFS='user_pref("media.hardware-video-decoding.enabled", false);' LOOPS="1 2 3 4 5 6 7 8" STEP=15 FILMS=av1_480p.mp4 sh
