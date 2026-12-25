#!/usr/bin/env python3
# loudness of a recorded wav, one line for every second (peak, effective, main frequency by zero crossings, longest gap in ms)
import wave, sys, array, math, signal
signal.signal(signal.SIGPIPE, signal.SIG_DFL)
w = wave.open(sys.argv[1], 'rb'); r = w.getframerate(); c = w.getnchannels()
d = array.array('h', w.readframes(w.getnframes()))[0::c]
print('%.1f s, %d Hz' % (len(d) / r, r))
step = r * int(sys.argv[2]) if len(sys.argv) > 2 else r
for i in range(0, len(d), step):
    x = d[i:i + step]
    if len(x) < r // 10: break
    peak = max(max(x), -min(x)); rms = math.sqrt(sum(v * v for v in x) / len(x))
    zc = sum(1 for a, b in zip(x, x[1:]) if a < 0 <= b); gap = run = 0
    for v in x:
        run = run + 1 if -30 < v < 30 else 0
        gap = max(gap, run)
    print('%4d s  peak %5d  rms %5d  %4d Hz  gap %d ms' % (i // r, peak, rms, zc * r // len(x), gap * 1000 // r))
