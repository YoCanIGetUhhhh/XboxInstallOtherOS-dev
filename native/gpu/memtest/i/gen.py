#!/usr/bin/env python3
"""gen.py SEED FUNCTIONS > code.S : functions of random instructions.  Each one takes its numbers from a buffer (r15), works with all
registers, flags, vectors and the buffer, and writes everything back.  The result may depend on nothing else: not on undefined flags,
and not on interrupts, faults and other threads."""
import random, sys
R = random.Random(int(sys.argv[1])); COUNT = int(sys.argv[2]); KIND = sys.argv[3] if len(sys.argv) > 3 else 'all'
W = {}
for a, b, c, d in (('rax', 'eax', 'ax', 'al'), ('rbx', 'ebx', 'bx', 'bl'), ('rcx', 'ecx', 'cx', 'cl'), ('rdx', 'edx', 'dx', 'dl'), ('rsi', 'esi', 'si', 'sil'), ('rdi', 'edi', 'di', 'dil'), ('rbp', 'ebp', 'bp', 'bpl')):
    W[a] = {64: a, 32: b, 16: c, 8: d}
for i in range(8, 16):
    W['r%d' % i] = {64: 'r%d' % i, 32: 'r%dd' % i, 16: 'r%dw' % i, 8: 'r%db' % i}
GP = ['rax', 'rbx', 'rcx', 'rdx', 'rsi', 'rdi', 'rbp', 'r8', 'r9', 'r10', 'r11', 'r12', 'r13']
PTR = {8: 'byte ptr ', 16: 'word ptr ', 32: 'dword ptr ', 64: 'qword ptr ', 128: 'xmmword ptr ', 256: 'ymmword ptr '}
ALL = set('COSZAP')
CC = {'o': 'O', 'no': 'O', 'b': 'C', 'ae': 'C', 'e': 'Z', 'ne': 'Z', 'be': 'CZ', 'a': 'CZ', 's': 'S', 'ns': 'S', 'p': 'P', 'np': 'P', 'l': 'SO', 'ge': 'SO', 'le': 'SOZ', 'g': 'SOZ'}
BIT = {'C': 1, 'P': 4, 'A': 16, 'Z': 64, 'S': 128, 'O': 2048}
SCR, OUT = 512, 2048


class F:
    def __init__(s, n):
        s.n, s.o, s.fl, s.lab, s.depth, s.sub = n, [], set(), 0, 0, []
    def e(s, t): s.o.append('    ' + t)
    def r(s, no=()): return R.choice([x for x in GP if x not in no])
    def label(s): s.lab += 1; return '.Lf%d_%d' % (s.n, s.lab)
    def disp(s, size, align=False):
        b = size // 8; k = R.randrange(SCR, SCR + 1024)
        if align or R.random() < .6: k &= ~(b - 1)
        if not align and R.random() < .12: k = 1024 - R.randrange(1, b) if b > 1 else 1023      # over the end of a page
        return k
    def mem(s, size, align=False, no=()):
        """an address in the buffer; sometimes with an index register"""
        k = s.disp(size, align)
        if R.random() < .7 or align: return PTR[size] + '[r15 + %d]' % k
        i = s.r(no); src = s.r()
        s.e('movzx %s, %s' % (W[i][32], W[src][8])); sc = R.choice((1, 2)); return PTR[size] + '[r15 + %s*%d + %d]' % (i, sc, R.randrange(SCR, SCR + 500))
    def imm(s, size):
        v = R.choice((R.randrange(-128, 128), R.randrange(-2**31, 2**31), 1, -1, 0, 0x7fffffff, -2**31))
        if size == 8: v = (v + 128) % 256 - 128
        if size == 16: v = (v + 32768) % 65536 - 32768
        return v
    def size(s): return R.choice((8, 16, 32, 32, 32, 64, 64, 64))
    # ---- numbers
    def alu(s):
        op = R.choice(('add', 'sub', 'and', 'or', 'xor', 'cmp', 'test', 'adc', 'sbb', 'add', 'sub', 'cmp')); z = s.size()
        if op in ('adc', 'sbb') and 'C' not in s.fl: op = 'add'
        k = R.randrange(6); d = s.r()
        if k == 0 and op != 'test': m = s.mem(z, no=(d,)); s.e('%s %s, %s' % (op, W[d][z], m))
        elif k == 1: m = s.mem(z, no=(d,)); s.e('%s%s %s, %s' % ('lock ' if op not in ('cmp', 'test') and R.random() < .3 else '', op, m, W[d][z]))
        elif k == 2: m = s.mem(z); s.e('%s %s, %d' % (op, m, s.imm(z)))
        elif k == 3: s.e('%s %s, %d' % (op, W[d][z], s.imm(z)))
        else: s.e('%s %s, %s' % (op, W[d][z], W[s.r()][z]))
        s.fl = set('COSZP') if op in ('and', 'or', 'xor', 'test') else set(ALL)
    def one(s):
        op = R.choice(('inc', 'dec', 'neg', 'not')); z = s.size(); t = s.mem(z) if R.random() < .3 else W[s.r()][z]
        s.e('%s%s %s' % ('lock ' if '[' in t and R.random() < .3 else '', op, t))
        if op == 'neg': s.fl = set(ALL)
        elif op != 'not': s.fl = (s.fl & {'C'}) | set('OSZAP')
    def mov(s):
        k = R.randrange(9); z = s.size(); d = s.r()
        if k < 2: m = s.mem(z, no=(d,)); s.e('mov %s, %s' % (W[d][z], m))
        elif k < 4: m = s.mem(z, no=(d,)); s.e('mov %s, %s' % (m, W[d][z]))
        elif k == 4: s.e('mov %s, %d' % (W[d][z], s.imm(z)))
        elif k == 5: y = R.choice((8, 16)); s.e('%s %s, %s' % (R.choice(('movzx', 'movsx')), W[d][R.choice((32, 64))], W[s.r()][y] if R.random() < .5 else s.mem(y)))
        elif k == 6: s.e('movsxd %s, %s' % (d, W[s.r()][32]))
        elif k == 7: s.e('lea %s, [%s + %s*%d + %d]' % (W[d][R.choice((32, 64))], s.r(), s.r(), R.choice((1, 2, 4, 8)), R.randrange(-5000, 5000)))
        else: s.e(R.choice(('bswap %s' % W[d][R.choice((32, 64))], 'xchg %s, %s' % (W[d][z], W[s.r()][z]), 'cdqe', 'cwde', 'cbw')))
    def shift(s):
        op = R.choice(('shl', 'shr', 'sar', 'rol', 'ror', 'rcl', 'rcr', 'shl', 'shr')); z = R.choice((32, 64, 32, 64, 8, 16)); d = s.r(('rcx',)); k = R.randrange(3)
        if op in ('rcl', 'rcr') and 'C' not in s.fl: op = 'rol'
        rot = op in ('rol', 'ror', 'rcl', 'rcr'); t = s.mem(z, no=('rcx',)) if R.random() < .2 else W[d][z]
        if k == 0: s.e('%s %s, 1' % (op, t)); s.fl = (s.fl & set('SZAP')) | set('CO') if rot else set('COSZP')
        elif k == 1:
            n = R.randrange(1, z); s.e('%s %s, %d' % (op, t, n))
            if n > 1: s.fl = (s.fl & set('SZAP')) | {'C'} if rot else set('CSZP')
            else: s.fl = (s.fl & set('SZAP')) | set('CO') if rot else set('COSZP')
        else:
            if z < 32: s.e('and cl, 7'); s.fl = set('COSZP'); 
            s.e('%s %s, cl' % (op, t)); s.fl = s.fl & set('SZAPC') if rot else s.fl & set('CSZP')
    def dshift(s):
        op = R.choice(('shld', 'shrd')); z = R.choice((32, 64)); d = s.r(('rcx',)); n = R.randrange(1, z)
        if R.random() < .5: s.e('%s %s, %s, %d' % (op, W[d][z], W[s.r()][z], n)); s.fl = set('CSZP')
        else: s.e('%s %s, %s, cl' % (op, W[d][z], W[s.r()][z])); s.fl &= set('CSZP')
    def mul(s):
        k = R.randrange(4); z = R.choice((16, 32, 64)); d = s.r()
        if k == 0: s.e('imul %s, %s' % (W[d][z], W[s.r()][z] if R.random() < .6 else s.mem(z)))
        elif k == 1: s.e('imul %s, %s, %d' % (W[d][z], W[s.r()][z], s.imm(min(z, 32))))
        else: s.e('%s %s' % (R.choice(('mul', 'imul')), W[s.r()][s.size()]))
        s.fl = set('CO')
    def div(s):
        z = R.choice((8, 16, 32, 64)); d = s.r(('rax', 'rdx'))
        if R.random() < .5:
            if z == 8: s.e('movzx eax, al')
            else: s.e('xor edx, edx')
            s.e('or %s, 1' % W[d][z]); s.e('div %s' % W[d][z])
        else:
            if z == 8: s.e('sar al, 1'); s.e('cbw')
            else: s.e('sar %s, 1' % W['rax'][z]); s.e({16: 'cwd', 32: 'cdq', 64: 'cqo'}[z])
            s.e('or %s, 1' % W[d][z]); s.e('idiv %s' % W[d][z])
        s.fl = set()
    def bits(s):
        k = R.randrange(9); z = R.choice((16, 32, 64)); d, a = s.r(), s.r()
        if k == 0: s.e('%s %s, %d' % (R.choice(('bt', 'bts', 'btr', 'btc')), W[d][z] if R.random() < .5 else s.mem(z), R.randrange(z))); s.fl = (s.fl & {'Z'}) | {'C'}
        elif k == 1: s.e('%s %s, %s' % (R.choice(('bt', 'bts', 'btr', 'btc')), W[d][z], W[a][z])); s.fl = (s.fl & {'Z'}) | {'C'}
        elif k == 2: i = s.r(); s.e('movzx %s, %s' % (W[i][32], W[a][8])); s.e('%s%s dword ptr [r15 + %d], %s' % ((lambda o: ('lock ' if o != 'bt' and R.random() < .5 else '', o))(R.choice(('bt', 'bts', 'btr', 'btc'))) + (R.randrange(SCR, SCR + 900) & ~3, W[i][32]))); s.fl = (s.fl & {'Z'}) | {'C'}
        elif k == 3: s.e('or %s, %d' % (W[a][z], R.choice((1, 64)))); s.e('%s %s, %s' % (R.choice(('bsf', 'bsr')), W[d][z], W[a][z])); s.fl = {'Z'}
        elif k == 4: s.e('%s %s, %s' % (R.choice(('tzcnt', 'lzcnt')), W[d][z], W[a][z])); s.fl = set('CZ')
        elif k == 5: s.e('popcnt %s, %s' % (W[d][z], W[a][z])); s.fl = set(ALL)
        elif k == 6: s.e('crc32 %s, %s' % (W[d][32], W[a][R.choice((8, 16, 32))]))
        else:
            z = R.choice((32, 64)); b = s.r(); op = R.choice(('andn', 'bextr', 'bzhi', 'blsi', 'blsr', 'blsmsk', 'mulx', 'pdep', 'pext', 'rorx', 'sarx', 'shlx', 'shrx'))
            D, A, B = W[d][z], W[a][z], W[b][z]
            if op in ('blsi', 'blsr', 'blsmsk'): s.e('%s %s, %s' % (op, D, A)); s.fl = set('COSZ')
            elif op == 'rorx': s.e('rorx %s, %s, %d' % (D, A, R.randrange(z)))
            elif op == 'mulx':
                if d != a: s.e('mulx %s, %s, %s' % (D, A, B))
            else:
                s.e('%s %s, %s, %s' % (op, D, A, B))
                if op == 'andn': s.fl = set('COSZ')
                if op == 'bextr': s.fl = set('COZ')
                if op == 'bzhi': s.fl = set('COSZ')
    def adx(s):
        if 'C' in s.fl: s.e('adcx %s, %s' % (s.r(), s.r()))
        if 'O' in s.fl: s.e('adox %s, %s' % (s.r(), s.r()))
    def cc(s):
        c = [x for x in CC if set(CC[x]) <= s.fl]; return R.choice(c) if c else None
    def use(s):
        c = s.cc(); k = R.randrange(5)
        if not c: s.alu(); c = s.cc()
        if k == 0: s.e('set%s %s' % (c, W[s.r()][8] if R.random() < .7 else s.mem(8)))
        elif k == 1: z = R.choice((16, 32, 64)); s.e('cmov%s %s, %s' % (c, W[s.r()][z], W[s.r()][z] if R.random() < .7 else s.mem(z)))
        elif k == 2:
            d = s.r()
            m = sum(BIT[x] for x in s.fl); s.e('pushfq'); s.e('pop %s' % d); s.e('and %s, %d' % (W[d][32], m)); s.fl = set('COSZP')
        elif k == 3: s.e('lahf'); s.e('and ah, %d' % sum(BIT[x] for x in s.fl if x != 'O')); s.fl = set('COSZP')
        else:
            l = s.label(); f = None; s.e('j%s %s' % (c, l)); f = set(s.fl)
            for _ in range(R.randrange(1, 6)): s.step(False)
            s.o.append(l + ':'); s.fl &= f
    def carry(s):
        s.e(R.choice(('clc', 'stc', 'cmc') if 'C' in s.fl else ('clc', 'stc'))); s.fl |= {'C'}
        for _ in range(R.randrange(1, 5)):
            z = R.choice((32, 64)); s.e('%s %s, %s' % (R.choice(('adc', 'sbb')), W[s.r()][z], W[s.r()][z] if R.random() < .7 else s.mem(z))); s.fl = set(ALL)
    def swap(s):
        z = s.size(); d = s.r(('rax',)); k = R.randrange(5)
        if k == 0: m = s.mem(z, no=(d,)); s.e('xchg %s, %s' % (m, W[d][z]))
        elif k == 1: m = s.mem(z, no=(d,)); s.e('%sxadd %s, %s' % (R.choice(('', 'lock ')), m, W[d][z])); s.fl = set(ALL)
        elif k == 2:
            m = s.mem(z, no=(d, 'rax')); 
            if R.random() < .6: s.e('mov %s, %s' % (W['rax'][z], m))
            s.e('%scmpxchg %s, %s' % (R.choice(('', 'lock ')), m, W[d][z])); s.fl = set(ALL)
        elif k == 3:
            k_ = R.randrange(SCR, SCR + 1000) & ~15
            if R.random() < .6: s.e('mov rax, [r15 + %d]' % k_); s.e('mov rdx, [r15 + %d]' % (k_ + 8))
            s.e('%scmpxchg16b xmmword ptr [r15 + %d]' % (R.choice(('', 'lock ')), k_)); s.fl = (s.fl - set('Z')) | {'Z'}
        else: s.e('xchg %s, %s' % (W[d][z], W[s.r()][z]))
    def string(s):
        k = R.randrange(6); u, z = R.choice((('b', 8), ('w', 16), ('d', 32), ('q', 64))); n = R.choice((0, 1, 2, 3, 7, 8, 15, 16, 31, 40)); b = z // 8
        if n * b > 480: n = 480 // b
        s.e('mov ecx, %d' % n); s.e('lea rdi, [r15 + %d]' % R.randrange(SCR, SCR + 1024 - n * b)); s.e('lea rsi, [r15 + %d]' % R.randrange(SCR, SCR + 1024 - n * b))
        back = R.random() < .15 and n
        if back: s.e('add rdi, %d' % ((n - 1) * b)); s.e('add rsi, %d' % ((n - 1) * b)); s.e('std')
        if k < 2: s.e('rep movs%s' % u)
        elif k == 2: s.e('rep stos%s' % u)
        elif k == 3: s.e('cmp eax, eax'); s.e('%s cmps%s' % (R.choice(('repe', 'repne')), u)); s.fl = set(ALL)
        elif k == 4: s.e('cmp eax, eax'); s.e('%s scas%s' % (R.choice(('repe', 'repne')), u)); s.fl = set(ALL)
        else: s.e('lods%s' % u); s.e('stos%s' % u)
        if back:
            s.e('cld')
            if k in (0, 1, 2, 5): s.fl = set(ALL) if n else s.fl
        elif k in (0, 1, 2, 5): pass
        if back and k in (0, 1, 2, 5): s.fl = set(ALL)      # from the two additions
        s.e('sub rdi, r15'); s.e('sub rsi, r15'); s.fl = set(ALL) - {'A'}
    def stack(s):
        k = R.randrange(4)
        if k == 0:
            a = [s.r() for _ in range(R.randrange(1, 5))]
            for x in a: s.e('push %s' % x)
            for _ in range(R.randrange(3)): s.step(False)
            for x in a: s.e('pop %s' % s.r())
        elif k == 1: s.e('push %s' % s.mem(64)); s.e('pop %s' % s.mem(64))
        elif k == 2: z = R.choice((32, 64)); w = R.randrange(0, 56); s.e('sub rsp, 64'); s.e('mov [rsp + %d], %s' % (w, W[s.r()][z])); s.e('mov %s, [rsp + %d]' % (W[s.r()][z], w)); s.e('add rsp, 64'); s.fl = set()
        else:
            l = s.label(); b = F(s.n); b.lab = s.lab + 1000; b.depth = 9
            for _ in range(R.randrange(1, 7)): b.step(False)
            s.lab = b.lab; s.sub.append((l, b.o))
            if R.random() < .4 and not s.depth: s.e('lea r14, %s[rip]' % l); s.e('call r14'); s.e('xor r14d, r14d')
            else: s.e('call %s' % l)
            s.fl = set()
    def loop(s):
        l = s.label(); n = R.choice((2, 3, 5, 9, 30)); s.depth += 1; s.e('mov r14d, %d' % n); s.o.append(l + ':'); s.fl = set()
        for _ in range(R.randrange(1, 7)): s.step(False)
        s.depth -= 1; k = R.randrange(3)
        s.e(('dec r14d', 'sub r14d, 1', 'add r14d, -1')[k]); s.fl = (s.fl & {'C'}) | set('OSZAP') if k == 0 else set(ALL); s.e('jnz %s' % l)
    # ---- vectors
    def x(s): return R.randrange(16)
    def sse(s):
        k = R.randrange(14); a, b = s.x(), s.x(); I = ('paddb', 'paddw', 'paddd', 'paddq', 'psubb', 'psubw', 'psubd', 'psubq', 'pand', 'pandn', 'por', 'pxor', 'pmullw', 'pmulhw', 'pmulhuw', 'pmuludq', 'pmuldq', 'pmulld', 'pmaddwd', 'pmaddubsw', 'psadbw', 'pavgb', 'pavgw', 'pminub', 'pmaxub', 'pminsw', 'pmaxsw', 'pminsd', 'pmaxud', 'pcmpeqb', 'pcmpeqd', 'pcmpgtb', 'pcmpgtw', 'pcmpgtd', 'pcmpeqq', 'pcmpgtq', 'punpcklbw', 'punpckhbw', 'punpcklwd', 'punpckldq', 'punpckhdq', 'punpcklqdq', 'punpckhqdq', 'packsswb', 'packuswb', 'packssdw', 'packusdw', 'pshufb', 'phaddd', 'phaddw', 'psignd', 'pabsd', 'pabsb', 'paddusb', 'paddsw', 'psubusw', 'psubsb')
        if k < 5: s.e('%s xmm%d, %s' % (R.choice(I), a, 'xmm%d' % b if R.random() < .7 else s.mem(128, True)))
        elif k == 5: s.e('%s xmm%d, %s' % (R.choice(('movdqu', 'movups', 'lddqu')), a, s.mem(128)))
        elif k == 6: s.e('%s %s, xmm%d' % (R.choice(('movdqu', 'movups')), s.mem(128), a))
        elif k == 7: s.e(R.choice(('movaps xmm%d, xmm%d', 'movdqa xmm%d, xmm%d', 'movq xmm%d, xmm%d', 'movhlps xmm%d, xmm%d', 'movlhps xmm%d, xmm%d', 'movshdup xmm%d, xmm%d', 'movddup xmm%d, xmm%d', 'movss xmm%d, xmm%d', 'movsd xmm%d, xmm%d')) % (a, b))
        elif k == 8: s.e('%s xmm%d, xmm%d, %d' % (R.choice(('pshufd', 'pshuflw', 'pshufhw', 'palignr', 'pblendw', 'shufps', 'blendps', 'shufpd')), a, b, R.randrange(256)))
        elif k == 9: s.e('%s xmm%d, %d' % (R.choice(('pslldq', 'psrldq', 'psllw', 'pslld', 'psllq', 'psrlw', 'psrld', 'psrlq', 'psraw', 'psrad')), a, R.randrange(20)))
        elif k == 10:
            t = R.randrange(6); d = s.r()
            if t == 0: s.e('movd xmm%d, %s' % (a, W[d][32]))
            elif t == 1: s.e('movq xmm%d, %s' % (a, d))
            elif t == 2: s.e('movq %s, xmm%d' % (d, a))
            elif t == 3: s.e('pmovmskb %s, xmm%d' % (W[d][32], a))
            elif t == 4: s.e('pinsrd xmm%d, %s, %d' % (a, W[d][32], R.randrange(4)))
            else: s.e('pextrq %s, xmm%d, %d' % (d, a, R.randrange(2)))
        elif k == 11: s.e('ptest xmm%d, xmm%d' % (a, b)); s.fl = set(ALL)
        elif k == 12: s.e(R.choice(('movss xmm%d, %s' % (a, s.mem(32)), 'movsd xmm%d, %s' % (a, s.mem(64)), 'movhps xmm%d, %s' % (a, s.mem(64)), 'movlps xmm%d, %s' % (a, s.mem(64)), 'movss %s, xmm%d' % (s.mem(32), a), 'movsd %s, xmm%d' % (s.mem(64), a), 'movhps %s, xmm%d' % (s.mem(64), a), 'movq %s, xmm%d' % (s.mem(64), a))))
        else: s.e('pblendvb xmm%d, xmm%d, xmm0' % (a, b))
    def fl_num(s, a):      # ordinary numbers in the register
        s.e('cvtdq2ps xmm%d, xmm%d' % (a, s.x()) if R.random() < .5 else 'cvtdq2pd xmm%d, xmm%d' % (a, s.x()))
    def sfp(s):
        a, b = s.x(), s.x(); t = R.choice(('ps', 'pd', 'ss', 'sd')); k = R.randrange(9)
        if k < 5: s.e('%s%s xmm%d, xmm%d' % (R.choice(('add', 'sub', 'mul', 'div', 'min', 'max', 'sqrt')), t, a, b))
        elif k == 5: s.e('cmp%s xmm%d, xmm%d, %d' % (t, a, b, R.randrange(8)))
        elif k == 6: s.e('%s%s xmm%d, xmm%d' % (R.choice(('ucomi', 'comi')), R.choice(('ss', 'sd')), a, b)); s.fl = set(ALL)
        elif k == 7:
            d = s.r(); s.e(R.choice(('cvtsi2sd xmm%d, %s' % (a, R.choice((d, W[d][32]))), 'cvtsi2ss xmm%d, %s' % (a, R.choice((d, W[d][32]))), 'cvttsd2si %s, xmm%d' % (R.choice((d, W[d][32])), a), 'cvtss2si %s, xmm%d' % (W[d][32], a), 'cvtps2pd xmm%d, xmm%d' % (a, b), 'cvtpd2ps xmm%d, xmm%d' % (a, b), 'cvttps2dq xmm%d, xmm%d' % (a, b), 'cvtps2dq xmm%d, xmm%d' % (a, b), 'cvtss2sd xmm%d, xmm%d' % (a, b))))
        else: s.fl_num(a)
    def avx(s):
        a, b, c = s.x(), s.x(), s.x(); k = R.randrange(17); y = R.choice(('x', 'y', 'y'))
        I = ('vpaddb', 'vpaddd', 'vpaddq', 'vpsubw', 'vpsubd', 'vpand', 'vpandn', 'vpor', 'vpxor', 'vpmullw', 'vpmulld', 'vpmuludq', 'vpcmpeqb', 'vpcmpgtd', 'vpunpcklbw', 'vpunpckhdq', 'vpshufb', 'vpackuswb', 'vpminub', 'vpmaxsd', 'vandps', 'vxorps', 'vorpd', 'vpsadbw', 'vpavgb', 'vphaddd', 'vunpcklps', 'vpsllvd', 'vpsrlvq', 'vpsravd', 'vpermd', 'vpermps')
        if k < 6: o = R.choice(I); q = 'y' if o.startswith('vperm') else y; s.e('%s %smm%d, %smm%d, %s' % (o, q, a, q, b, '%smm%d' % (q, c) if R.random() < .7 else s.mem(256 if q == 'y' else 128)))
        elif k == 6: s.e('vmovdqu %smm%d, %s' % (y, a, s.mem(256 if y == 'y' else 128)))
        elif k == 7: s.e('vmovdqu %s, %smm%d' % (s.mem(256 if y == 'y' else 128), y, a))
        elif k == 8: s.e(R.choice(('vextracti128 xmm%d, ymm%d, %d' % (a, b, R.randrange(2)), 'vinserti128 ymm%d, ymm%d, xmm%d, %d' % (a, b, c, R.randrange(2)), 'vperm2i128 ymm%d, ymm%d, ymm%d, %d' % (a, b, c, R.randrange(256)), 'vpermq ymm%d, ymm%d, %d' % (a, b, R.randrange(256)), 'vpalignr ymm%d, ymm%d, ymm%d, %d' % (a, b, c, R.randrange(32)), 'vpblendd ymm%d, ymm%d, ymm%d, %d' % (a, b, c, R.randrange(256)), 'vshufps ymm%d, ymm%d, ymm%d, %d' % (a, b, c, R.randrange(256)))))
        elif k == 9: s.e(R.choice(('vpbroadcastb ymm%d, xmm%d', 'vpbroadcastd ymm%d, xmm%d', 'vpbroadcastq ymm%d, xmm%d', 'vpmovzxbw ymm%d, xmm%d', 'vpmovsxwd ymm%d, xmm%d', 'vmovaps ymm%d, ymm%d', 'vmovdqa xmm%d, xmm%d', 'vpabsd ymm%d, ymm%d')) % (a, b))
        elif k == 10: s.e('%s %smm%d, %smm%d, %d' % (R.choice(('vpslld', 'vpsrlq', 'vpsraw', 'vpslldq', 'vpsrldq')), y, a, y, b, R.randrange(20)))
        elif k == 11: s.e('vpmovmskb %s, ymm%d' % (W[s.r()][32], a))
        elif k == 12: s.e('vptest ymm%d, ymm%d' % (a, b)); s.fl = set(ALL)
        elif k == 13: s.e('vcvtdq2ps ymm%d, ymm%d' % (a, b)); s.e('vaddps ymm%d, ymm%d, ymm%d' % (b, a, c)); s.e('vmulps %smm%d, %smm%d, %smm%d' % (y, c, y, a, y, b))
        elif k == 14: s.e('vcvtdq2pd ymm%d, xmm%d' % (a, b)); s.e('%s ymm%d, ymm%d, ymm%d' % (R.choice(('vfmadd231pd', 'vfnmadd132pd', 'vfmsub213pd', 'vfmadd213ps')), a, b, c))
        elif k == 15: s.e(R.choice(('vzeroupper', 'vpblendvb ymm%d, ymm%d, ymm%d, ymm%d' % (a, b, c, s.x()), 'vmovd xmm%d, %s' % (a, W[s.r()][32]), 'vmovq %s, xmm%d' % (s.r(), a), 'vpmaskmovd ymm%d, ymm%d, %s' % (a, b, s.mem(256)), 'vpmaskmovd %s, ymm%d, ymm%d' % (s.mem(256), a, b))))
        else:   # memory copied as a library does it
            n = R.randrange(1, 5); p, q = R.randrange(SCR, SCR + 1024 - 128), R.randrange(SCR, SCR + 1024 - 128)
            for i in range(n): s.e('vmovdqu ymm%d, ymmword ptr [r15 + %d]' % (i, p + 32 * i))
            for i in range(n): s.e('vmovdqu ymmword ptr [r15 + %d], ymm%d' % (q + 32 * i, i))
            if R.random() < .3: s.e('vzeroupper')
    def mx(s): s.e('ldmxcsr dword ptr [r15 + %d]' % R.choice((OUT + 1000, OUT + 1004, OUT + 1008, OUT + 1012)))
    def x87(s):
        n = 0
        for _ in range(R.randrange(1, 4)):
            s.e(R.choice(('fild dword ptr [r15 + %d]' % s.disp(32), 'fild qword ptr [r15 + %d]' % s.disp(64), 'fild word ptr [r15 + %d]' % s.disp(16), 'fld1', 'fldpi', 'fldz'))); n += 1
        for _ in range(R.randrange(1, 6)):
            k = R.randrange(8)
            if k < 3 and n > 1: s.e('%s st(%d), st' % (R.choice(('fadd', 'fsub', 'fmul', 'fsubr')), R.randrange(1, n)))
            elif k == 3 and n > 1: s.e('fxch st(1)')
            elif k == 4: s.e(R.choice(('fchs', 'fabs', 'fld1\n    faddp')))
            elif k == 5 and n > 1: s.e(R.choice(('fcomi st, st(1)', 'fucomi st, st(1)'))); s.fl = set('CZP')
            elif k == 6: s.e('fabs'); s.e('fsqrt')
            elif k == 7: s.e('fmul dword ptr [r15 + %d]' % (OUT + 1016))
        while n: s.e(R.choice(('fstp tbyte ptr [r15 + %d]' % s.disp(64), 'fstp qword ptr [r15 + %d]' % s.disp(64), 'fistp qword ptr [r15 + %d]' % s.disp(64), 'fistp dword ptr [r15 + %d]' % s.disp(32)))); n -= 1
    def mmx(s):
        a, b = R.randrange(8), R.randrange(8); s.e('movq mm%d, qword ptr [r15 + %d]' % (a, s.disp(64))); s.e('movq mm%d, qword ptr [r15 + %d]' % (b, s.disp(64)))
        for _ in range(R.randrange(1, 4)): s.e('%s mm%d, mm%d' % (R.choice(('paddb', 'paddw', 'pxor', 'pmullw', 'punpcklbw', 'pcmpeqd', 'psubusb', 'pmaddwd')), a, b))
        s.e('movq qword ptr [r15 + %d], mm%d' % (s.disp(64), a)); s.e('emms')
    def step(s, top=True):
        t = [(s.alu, 22), (s.one, 7), (s.mov, 22), (s.shift, 9), (s.dshift, 2), (s.mul, 4), (s.div, 2), (s.bits, 8), (s.use, 18), (s.carry, 3), (s.swap, 5), (s.adx, 1)] if KIND != 'vec' else [(s.alu, 6), (s.mov, 6), (s.use, 4)]
        if KIND != 'int': t += [(s.sse, 14), (s.sfp, 8), (s.avx, 14), (s.x87, 2), (s.mmx, 1), (s.mx, 1)]
        if s.depth < 9: t += [(s.string, 4), (s.stack, 5)]
        if top and not s.depth: t += [(s.loop, 6)]
        R.choices([a for a, b in t], [b for a, b in t])[0]()
    def text(s):
        """from the buffer: 0 numbers for the registers, 128 for the vectors"""
        p = ['.globl f%d' % s.n, '.p2align %d' % R.choice((0, 4, 5)), 'f%d:' % s.n]
        for x in ('rbx', 'rbp', 'r12', 'r13', 'r14', 'r15'): p.append('    push ' + x)
        p += ['    mov r15, rdi', '    fninit', '    ldmxcsr dword ptr [r15 + %d]' % (OUT + 1000)]
        p += ['    vmovdqu ymm%d, ymmword ptr [r15 + %d]' % (i, (128 + 24 * i) & ~7) for i in range(16)] + ['    mov %s, [r15 + %d]' % (x, 8 * i) for i, x in enumerate(GP)] + ['    xor r14d, r14d']
        s.fl = set('COSZP'); n = R.choice((10, 40, 80, 120))
        for _ in range(n): s.step()
        q = ['    pushfq', '    pop qword ptr [r15 + %d]' % (OUT + 512), '    and dword ptr [r15 + %d], %d' % (OUT + 512, sum(BIT[x] for x in s.fl)), '    mov dword ptr [r15 + %d], 0' % (OUT + 516)]
        q += ['    mov [r15 + %d], %s' % (OUT + 520 + 8 * i, x) for i, x in enumerate(GP)] + ['    vmovdqu ymmword ptr [r15 + %d], ymm%d' % (OUT + 32 * i, i) for i in range(16)]
        q += ['    stmxcsr dword ptr [r15 + %d]' % (OUT + 640), '    fnstsw word ptr [r15 + %d]' % (OUT + 644), '    fnstcw word ptr [r15 + %d]' % (OUT + 646), '    cld', '    vzeroupper']
        for x in ('r15', 'r14', 'r13', 'r12', 'rbp', 'rbx'): q.append('    pop ' + x)
        q.append('    ret')
        for l, b in s.sub: q += [l + ':'] + b + ['    ret']
        return p + s.o + q


print('.intel_syntax noprefix\n.section .fcode, "ax"\n.p2align 12\n.globl code_start, code_end\ncode_start:')
n = 0
for i in range(COUNT): print('\n'.join(F(i).text()))
print('.p2align 12\ncode_end:\n.data\n.globl ftab, fcount\nfcount: .quad %d\nftab:' % COUNT)
for i in range(COUNT): print('.quad f%d' % i)
print('.section .note.GNU-stack,"",@progbits')
