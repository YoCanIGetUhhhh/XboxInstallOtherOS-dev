# footer.py FILE BYTES : the last 512 bytes of a VHD of fixed size
import struct, sys, uuid
f, size = sys.argv[1], int(sys.argv[2]); s = size // 512
if s >= 65535 * 16 * 63: s = 65535 * 16 * 63
n, h = 63, 16; c = s // n // h
if c > 65535: n, h = 255, 16; c = min(65535, s // n // h)
b = struct.pack(">8sIIQI4sI4sQQHBBII16sB427s", b"conectix", 2, 0x10000, 0xffffffffffffffff, 0, b"test", 0x10000, b"Wi2k", size, size, c, h, n, 2, 0, uuid.uuid4().bytes, 0, b"")
b = b[:64] + struct.pack(">I", ~sum(b) & 0xffffffff) + b[68:]; assert len(b) == 512
with open(f, "r+b") as o:
    o.write(b"\0" * (4 << 20)); o.seek(size); o.write(b)
