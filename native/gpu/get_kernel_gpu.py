"""Gets a Linux kernel and its virtio-gpu driver (Ubuntu 24.04): get_kernel_gpu.py mirror suite
Writes vmlinuz-gpu, virtio_dma_buf.ko and virtio-gpu.ko. Needs the zstd program."""
import hashlib, io, lzma, re, subprocess, sys, tarfile, urllib.request
mirror, suite = sys.argv[1:3]


def get(u):
    for n in range(4):
        try:
            with urllib.request.urlopen(u, timeout=180) as r:
                return r.read()
        except Exception as e:
            err = e
    sys.exit("download failed: %s (%s)" % (u, err))


idx = {}
for b in lzma.decompress(get("%s/dists/%s/main/binary-amd64/Packages.xz" % (mirror, suite))).decode().split("\n\n"):
    f = dict(l.split(": ", 1) for l in b.split("\n") if ": " in l and l[0] != " ")
    m = re.fullmatch(r"(linux-image-unsigned|linux-modules)-6\.8\.0-(\d+)-generic", f.get("Package", ""))
    if m:
        idx.setdefault(int(m[2]), {})[m[1]] = f
v = max(k for k in idx if len(idx[k]) == 2)


def files(f, want):
    deb = get("%s/%s" % (mirror, f["Filename"]))
    if hashlib.sha256(deb).hexdigest() != f["SHA256"]:
        sys.exit("checksum mismatch")
    pos = 8
    while pos < len(deb):
        name = deb[pos:pos + 16].decode().strip().rstrip("/"); size = int(deb[pos + 48:pos + 58])
        if name.startswith("data.tar"):
            body = deb[pos + 60:pos + 60 + size]
            if name.endswith(".zst"):
                body = subprocess.run(["zstd", "-dc"], input=body, stdout=subprocess.PIPE, check=True).stdout
            for m in (t := tarfile.open(fileobj=io.BytesIO(body), mode="r:*")):
                for w, out in want.items():
                    if m.isfile() and re.search(w, m.name):
                        d = t.extractfile(m).read()
                        if m.name.endswith(".zst"):
                            d = subprocess.run(["zstd", "-dc"], input=d, stdout=subprocess.PIPE, check=True).stdout
                        open(out, "wb").write(d); print(f["Package"], m.name, len(d))
        pos += 60 + size + (size & 1)


files(idx[v]["linux-image-unsigned"], {r"/boot/vmlinuz": "vmlinuz-gpu"})
files(idx[v]["linux-modules"], {r"/virtio_dma_buf\.ko": "virtio_dma_buf.ko", r"/virtio-gpu\.ko": "virtio-gpu.ko"})
