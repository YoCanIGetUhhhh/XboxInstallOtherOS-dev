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
if n % 2**30: sys.exit("::error::the disk is not complete, the download was cut off: start this run again")
