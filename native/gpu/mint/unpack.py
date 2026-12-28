# unpack.py FILE.zst DISK : a disk file with holes where there is nothing
import subprocess, sys, zstandard
src, dst = sys.argv[1:]
open(dst, "wb").close(); subprocess.run(["fsutil", "sparse", "setflag", dst], check=True)
n = 0; zero = bytes(1 << 20)
with open(src, "rb") as f, open(dst, "r+b") as o:
    r = zstandard.ZstdDecompressor().stream_reader(f, read_size=1 << 22)
    while True:
        b = r.read(1 << 20)
        if not b: break
        if b != zero[:len(b)]: o.seek(n); o.write(b)
        n += len(b)
    o.truncate(n)
print("disk of %.1f GB unpacked" % (n / 2**30))
h = open(dst, "rb").read(1024)      # the disk says itself how long it is: the second header of GPT is in its last sector
need = (int.from_bytes(h[544:552], "little") + 1) * 512 if h[512:520] == b"EFI PART" else max([(int.from_bytes(h[k + 8:k + 12], "little") + int.from_bytes(h[k + 12:k + 16], "little")) * 512 for k in range(446, 510, 16)])
if n < need: sys.exit("::error::the disk is not complete (%.1f of %.1f GB), the download was cut off: start this run again" % (n / 2**30, need / 2**30))
