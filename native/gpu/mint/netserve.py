import asyncio, sys
n = 0
PAT = b''.join(bytes([(i * 7 + (i >> 8)) & 255 for i in range(j, j + 256)]) for j in range(0, 1 << 17, 256))      # it repeats after 65536
def pat(at, m): a = at & 65535; return PAT[a:a + m] if a + m <= len(PAT) else (PAT[:65536] * (m // 65536 + 2))[a:a + m]
async def h(r, w):
    global n
    n += 1
    try:
        while True:
            l = await r.readline()
            if not l: break
            t = l.strip()
            if t[:1] in (b'P', b'Q') and b' ' in t:
                k, p = int(t[1:].split()[0]), int(t.split()[1]) / 1e6; n0 = 0; ok = True
                while n0 < k:
                    if t[:1] == b'P':
                        m = min(65536, k - n0); w.write(pat(n0, m)); await w.drain(); n0 += m
                    else:
                        d = await r.read(65536)
                        if not d: ok = False; break
                        ok &= d == pat(n0, len(d)); n0 += len(d)
                        if p: await asyncio.sleep(p)
                if t[:1] == b'Q': w.write(b'good\n' if ok else b'bad\n')
            elif t.lstrip(b'-').isdigit() and len(t) > 5:
                k = int(t); b = bytes(1 << 17)
                if k > 0:
                    while k > 0: w.write(b[:min(k, len(b))]); k -= len(b); await w.drain()
                else:
                    k = -k
                    while k > 0:
                        d = await r.read(1 << 17)
                        if not d: break
                        k -= len(d)
                    w.write(b'ok\n')
            else: w.write(l)
            await w.drain()
    except Exception: pass
    w.close()
async def main():
    s = await asyncio.start_server(h, '127.0.0.1', int(sys.argv[1]), limit=1 << 20, backlog=1000)
    async with s: await s.serve_forever()
asyncio.run(main())
