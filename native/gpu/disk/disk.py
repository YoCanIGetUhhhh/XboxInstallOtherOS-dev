"""On Windows: a volume of 2 GB with a disk file that can grow, an old disk file with its full size and a filler.
   Runs the engine, prints the space that the files take, and makes room when the engine has paused Linux."""
import ctypes, os, socket, subprocess, sys, time
W = os.getcwd().replace("\\", "/")
k = ctypes.windll.kernel32

def size(path):
    hi = ctypes.c_ulong(0)
    k.GetCompressedFileSizeW.restype = ctypes.c_ulong
    lo = k.GetCompressedFileSizeW(ctypes.c_wchar_p(path), ctypes.byref(hi))
    return (hi.value << 32) + lo

def run(*a):
    r = subprocess.run(a, capture_output=True, text=True); print("$", " ".join(a), "->", r.returncode, (r.stdout + r.stderr).strip()[-300:], flush=True)

open("dp.txt", "w").write('create vdisk file="%s\\small.vhdx" maximum=2100 type=expandable\nselect vdisk file="%s\\small.vhdx"\nattach vdisk\ncreate partition primary\nformat fs=ntfs quick\nassign letter=S\n' % ((os.getcwd(),) * 2))
run("diskpart", "/s", "dp.txt")
open("S:/vdb.img", "wb").close(); run("fsutil", "sparse", "setflag", "S:\\vdb.img"); run("fsutil", "file", "seteof", "S:\\vdb.img", str(6 << 30))
with open("S:/vdc.img", "wb") as f:
    for i in range(300): f.write(b"\x55" * (1 << 20))
with open("S:/filler.bin", "wb") as f:
    for i in range(500): f.write(b"\xaa" * (1 << 20))
run("fsutil", "volume", "diskfree", "S:")
env = dict(os.environ, UWP_GPU_TIMING="1")
args = ["app/gpu_runner.exe", W + "/app/" + ("qemu_quick.dll" if os.path.exists("app/qemu_quick.dll") else "qemu_turbo.dll"), W + "/out.txt", "qemu-system-x86_64", "-L", W + "/app/pc-bios", "-M", "pc,usb=off", "-accel", "tcg,thread=multi,tb-size=512",
        "-cpu", "max,-la57,-pku,-3dnow,-3dnowext", "-smp", "3", "-m", "3072", "-nodefaults", "-monitor", "tcp:127.0.0.1:4446,server=on,wait=off", "-serial", "file:" + W + "/serial.txt",
        "-display", "none", "-vga", "std", "-kernel", "vmlinuz", "-initrd", "initrd.img",
        "-drive", "file=" + W + "/disk.img,format=raw,if=none,id=hd0,snapshot=on", "-device", "virtio-blk-pci,drive=hd0",
        "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0,romfile=",
        "-drive", "file=S:/vdb.img,format=raw,if=none,id=hd1,cache=writeback,aio=threads,discard=unmap", "-device", "virtio-blk-pci,drive=hd1",
        "-drive", "file=S:/vdc.img,format=raw,if=none,id=hd2,cache=writeback,aio=threads,discard=unmap", "-device", "virtio-blk-pci,drive=hd2",
        "-append", "root=/dev/vda rw console=ttyS0 console=tty0 loglevel=4 systemd.show_status=0 systemd.mask=serial-getty@ttyS0.service panic=-1 script=http://10.0.2.2:8000/disk.sh", "-no-reboot"]
p = subprocess.Popen(args, env=env, stdout=open("runner.txt", "w"), stderr=subprocess.STDOUT)

def hmp(cmd):
    try:
        s = socket.create_connection(("127.0.0.1", 4446), 3); s.settimeout(3); d = b""
        while b"(qemu)" not in d: d += s.recv(4096)
        s.sendall(cmd.encode() + b"\n"); d = b""; time.sleep(0.4)
        while b"(qemu)" not in d: d += s.recv(4096)
        s.close(); return d.decode(errors="replace")
    except Exception as e: return "? %s" % e

t0 = time.time(); last = ""; seen = 0; paused = 0
while p.poll() is None and time.time() - t0 < 900:
    time.sleep(2)
    ser = open("serial.txt", errors="replace").read() if os.path.exists("serial.txt") else ""
    for l in ser[seen:].splitlines():
        if l.startswith("XFF"): print(l, flush=True)
    seen = len(ser) if ser.endswith("\n") or not ser else ser.rfind("\n") + 1
    free = ctypes.c_ulonglong(0); k.GetDiskFreeSpaceExW("S:\\", ctypes.byref(free), None, None)
    st = "" if time.time() - t0 < 15 else next((l.strip() for l in hmp("info status").splitlines() if "status:" in l), "?")
    now = "disk that grows %d MB, old disk %d MB, free %d MB, %s" % (size("S:\\vdb.img") >> 20, size("S:\\vdc.img") >> 20, free.value >> 20, st)
    if now != last: print("%6.1f %s" % (time.time() - t0, now), flush=True)
    last = now
    if "io-error" in st:
        paused += 1
        if paused == 3: os.remove("S:/filler.bin"); print("the filler is deleted", flush=True)
        if paused == 5: print("cont:", hmp("cont").strip()[-100:], flush=True); paused = 0
    if "XFF" in ser and " END" in ser.split("XFF")[-1]: break
if p.poll() is None: hmp("quit"); time.sleep(5); p.kill()
print("exit", p.poll()); print(open("runner.txt", errors="replace").read()[-1500:])
print("--- engine:"); print("\n".join(l[:300] for l in open("out.txt", errors="replace").read().splitlines() if "disk" in l or "rror" in l)[-4000:])
