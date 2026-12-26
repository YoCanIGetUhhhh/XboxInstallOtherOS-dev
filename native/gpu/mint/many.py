# Many connections at once: does each of them still get its data?  (Windows: QEMU looked at 64 sockets only)
import socket, time, urllib.request
def fetch(what, f):
    t = time.time()
    try: f(); print("%-34s %.2f s" % (what, time.time() - t), flush=True)
    except Exception as e: print("%-34s FAILED after %.1f s: %s" % (what, time.time() - t, e), flush=True)
def http(): urllib.request.urlopen("http://10.0.2.2:8000/many.py", timeout=12).read()
def dns(name):
    # straight to the name server of the virtual network, so that nothing is remembered
    q = b"\x12\x34\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00" + b"".join(bytes([len(p)]) + p.encode() for p in name.split(".")) + b"\0\0\1\0\1"
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(8); s.sendto(q, ("10.0.2.3", 53)); s.recv(600)
fetch("web page, no other connections", http); fetch("name, no other connections", lambda: dns("example.com"))
keep = []
for n in (40, 70, 100, 200):
    while len(keep) < n:
        try: keep.append(socket.create_connection(("10.0.2.2", 8000), timeout=8))
        except Exception as e: print("connection %d: %s" % (len(keep) + 1, e)); break
    fetch("web page, %d others open" % len(keep), http); fetch("name, %d others open" % len(keep), lambda: dns("example.org"))
for s in keep: s.close()
