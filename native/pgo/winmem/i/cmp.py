#!/usr/bin/env python3
"""cmp.py < output of the test: which numbers are different, by name"""
import subprocess, sys, re
GP = ['rax', 'rbx', 'rcx', 'rdx', 'rsi', 'rdi', 'rbp', 'r8', 'r9', 'r10', 'r11', 'r12', 'r13']
cur = None; parts = {}; done = []
def name(o):
    if o < 2048: return 'mem+%d' % o
    o -= 2048
    if o < 512: return 'ymm%d.%d' % (o // 32, o % 32 // 8)
    if o == 512: return 'flags'
    if o < 624: return GP[(o - 520) // 8]
    return 'mxcsr/x87' if o == 640 else 'out+%d' % o
for l in sys.stdin:
    if l.startswith('PART') and cur:
        w = l.split(); parts[int(w[1])] = w[3:]
        if int(w[1]) == 2048 + 640:
            f, s = cur; d = []
            for e in subprocess.run(['/tmp/wi/ref', f, s], capture_output=True, text=True, env={'V': '1'}).stdout.splitlines():
                e = e.split(); o = int(e[0])
                for k in range(8):
                    if o + k * 8 >= 2048 + 648: break
                    a, b = parts.get(o, ['?'] * 8)[k], e[2 + k]
                    if a != '?' and int(a, 16) != int(b, 16): d.append('%s: %x instead of %x' % (name(o + k * 8), int(a, 16), int(b, 16)))
            print('   function %s seed %s:' % (f, s), '; '.join(d[:12]), '(%d numbers)' % len(d)); cur = None
        continue
    m = re.search(r'function (\d+) seed (\d+)', l)
    if l.startswith('WRONG') and m: cur = m.groups(); parts = {}
    if not l.startswith('PART') and not re.match(r'memory|addresses|direct|time,|.*warning', l): print(l.rstrip()[:230])
