# qmpshots.py seconds every : pictures of a QEMU that has no app around it
import json, socket, sys, time
t0 = time.time(); s = None
while s is None and time.time() - t0 < 30:
    try: s = socket.create_connection(("127.0.0.1", 4455), 5)
    except OSError: time.sleep(0.5)
f = s.makefile("rw"); f.readline()
def ask(c, **a):
    f.write(json.dumps({"execute": c, "arguments": a} if a else {"execute": c}) + "\n"); f.flush()
    while True:
        r = json.loads(f.readline())
        if "event" in r: print("%.0f s: %s" % (time.time() - t0, r["event"]), flush=True); continue
        return r
ask("qmp_capabilities"); every = int(sys.argv[2]); print(ask("query-version")["return"]["package"], ask("query-version")["return"]["qemu"], flush=True)
while time.time() - t0 < int(sys.argv[1]):
    time.sleep(every)
    try: ask("screendump", filename="shots/host-%03d.ppm" % (time.time() - t0))
    except Exception as e: print("%.0f s: over (%s)" % (time.time() - t0, e), flush=True); break
