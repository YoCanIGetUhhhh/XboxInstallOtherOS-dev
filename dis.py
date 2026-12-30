import ctypes, sys
d = ctypes.WinDLL('d3dcompiler_47.dll')
P = ctypes.c_void_p
def data(p):
    vt = ctypes.cast(ctypes.cast(p, ctypes.POINTER(P))[0], ctypes.POINTER(P))
    ptr = ctypes.WINFUNCTYPE(P, P)(vt[3])(p)
    size = ctypes.WINFUNCTYPE(ctypes.c_size_t, P)(vt[4])(p)
    return ctypes.string_at(ptr, size)
for name, target in (('vs', b'vs_5_0'), ('ps', b'ps_5_0')):
    src = open(name + '.hlsl', 'rb').read()
    for what, flags in (('as ANGLE does it', 0xC000), ('strict', 0xC000 | (1 << 13))):
        code, err, dis = P(), P(), P()
        hr = d.D3DCompile(ctypes.c_char_p(src), ctypes.c_size_t(len(src)), name.encode(), None, None, b'main', target, flags, 0, ctypes.byref(code), ctypes.byref(err))
        print('=====', name, what, hex(hr & 0xffffffff))
        if err.value: print(data(err).decode(errors='replace')[:1500])
        if hr: continue
        b = data(code); open(name + '.dxbc', 'wb').write(b)
        d.D3DDisassemble(ctypes.c_char_p(b), ctypes.c_size_t(len(b)), 0, None, ctypes.byref(dis))
        print(data(dis).decode(errors='replace'))
