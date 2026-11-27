"""Minimal LHA (level 0/1, -lh0-/-lh5-/-lh6-/-lh7-) extractor."""
import sys, os, struct

class Bits:
    def __init__(s, d): s.d = d; s.p = 0; s.n = len(d) * 8
    def get(s, k):
        v = 0
        for _ in range(k):
            byte = s.d[s.p >> 3] if (s.p >> 3) < len(s.d) else 0
            v = (v << 1) | ((byte >> (7 - (s.p & 7))) & 1); s.p += 1
        return v

def build(lens):
    codes = {}
    code = 0
    maxl = max(lens) if lens else 0
    for l in range(1, maxl + 1):
        for sym, ll in enumerate(lens):
            if ll == l: codes[(l, code)] = sym; code += 1
        code <<= 1
    return codes

def dec(b, tab):
    if isinstance(tab, int): return tab
    code = 0; l = 0
    while True:
        code = (code << 1) | b.get(1); l += 1
        if (l, code) in tab: return tab[(l, code)]
        if l > 32: raise ValueError('bad code')

def read_pt(b, nn, nbit, special):
    n = b.get(nbit)
    if n == 0: return b.get(nbit)
    lens = []; i = 0
    while i < n:
        c = b.get(3)
        if c == 7:
            while b.get(1): c += 1
        lens.append(c); i += 1
        if i == special:
            z = b.get(2); lens += [0] * z; i += z
    lens += [0] * (nn - len(lens))
    return build(lens[:nn])

def read_c(b, pt):
    n = b.get(9)
    if n == 0: return b.get(9)
    lens = []; i = 0
    while i < n:
        c = dec(b, pt)
        if c <= 2:
            c = 1 if c == 0 else (b.get(4) + 3 if c == 1 else b.get(9) + 20)
            lens += [0] * c; i += c
        else:
            lens.append(c - 2); i += 1
    lens += [0] * (510 - len(lens))
    return build(lens[:510])

def unlh(data, size, dicbit):
    np_ = dicbit + 1; pbit = 4 if dicbit == 13 else 5
    b = Bits(data); out = bytearray(); left = 0
    while len(out) < size:
        if left == 0:
            left = b.get(16)
            pt = read_pt(b, 19, 5, 3); c = read_c(b, pt); p = read_pt(b, np_, pbit, -1)
        left -= 1
        x = dec(b, c)
        if x < 256: out.append(x)
        else:
            ln = x - 256 + 3
            j = dec(b, p)
            if j: j = (1 << (j - 1)) + b.get(j - 1)
            st = len(out) - j - 1
            for k in range(ln): out.append(out[st + k])
    return bytes(out[:size])

def main(path, dest):
    d = open(path, 'rb').read(); o = 0
    while o < len(d) and d[o]:
        hs = d[o]; method = d[o+2:o+7]; packed, orig = struct.unpack_from('<II', d, o+7)
        lvl = d[o+20]; nl = d[o+21]; name = d[o+22:o+22+nl].decode('latin-1')
        q = o + 2 + hs
        if lvl == 1:
            ext = struct.unpack_from('<H', d, q - 2)[0]; extt = 0
            while ext:
                if d[q] == 2: name = d[q+1:q+ext-2].decode('latin-1').replace('\xff', '/') + name
                extt += ext; nx = struct.unpack_from('<H', d, q + ext - 2)[0]; q += ext; ext = nx
            packed -= extt
        body = d[q:q+packed]
        if method == b'-lhd-': os.makedirs(os.path.join(dest, name), exist_ok=True)
        else:
            if method == b'-lh0-': out = body
            else: out = unlh(body, orig, {b'-lh5-': 13, b'-lh6-': 15, b'-lh7-': 16}[method])
            fn = os.path.join(dest, name.replace('\\', '/'))
            os.makedirs(os.path.dirname(fn) or '.', exist_ok=True)
            open(fn, 'wb').write(out); print(name, len(out))
        o = q + packed

main(sys.argv[1], sys.argv[2])
