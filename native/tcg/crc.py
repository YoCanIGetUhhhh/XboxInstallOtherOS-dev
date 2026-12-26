#!/usr/bin/env python3
"""crc.py <qemu-src>: the CRC32 instruction of the guest is one instruction of the host, not a loop for each bit.

Linux makes a checksum of each block of the file system that it changes, so a program that makes or removes many files (Steam
does that at each start, and when it installs a game) needs this all the time: 5 % of a CPU for the start of the Steam client.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("crc.py: %s: expected 1 match, found %d for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("crc: %s OK" % path)


sub("target/i386/ops_sse.h", [("""target_ulong helper_crc32(uint32_t crc1, target_ulong msg, uint32_t len)
{
""", """target_ulong helper_crc32(uint32_t crc1, target_ulong msg, uint32_t len)
{
#if defined(__SSE4_2__) && defined(__x86_64__)
    switch (len) {
    case 8:
        return __builtin_ia32_crc32qi(crc1, msg);
    case 16:
        return __builtin_ia32_crc32hi(crc1, msg);
    case 32:
        return __builtin_ia32_crc32si(crc1, msg);
    default:
        return __builtin_ia32_crc32di(crc1, msg);
    }
#endif
""")])
# It only calculates: the registers of the guest do not have to be stored for it.
sub("target/i386/tcg/ops_sse_header.h.inc", [("DEF_HELPER_3(crc32, tl, i32, tl, i32)", "DEF_HELPER_FLAGS_3(crc32, TCG_CALL_NO_RWG_SE, tl, i32, tl, i32)")])
