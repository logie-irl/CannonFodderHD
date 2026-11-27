#!/usr/bin/env python3
"""Read Cannon Fodder's disks (SPS IPF images) the way the game does.

The disks use Sensible Software's own format ("SOS"): after the boot block, each
track is one block of data after the sync $4489 $4489: 1539 longs, written as the
even bits of each long (1539 MFM longs) followed by its odd bits (1539 more). The
longs are 'SOS6', the track number (disk number << 16 | track), a check value,
then 6144 bytes of data (12 blocks of 512). Check: -'SOS6' + number - check -
sum(data) = 0.

Track 2 is the directory: 'Sensi disk', the number of entries (word at +26),
then 32-byte entries from +32: name (16 bytes), size (long at +16), track (+26),
block (+27), size again (+28). A file is a chain of blocks: 510 bytes of data,
then the next block's track and block number.

usage: sos.py DISK.ipf               list the files
       sos.py DISK.ipf OUTDIR        copy them out (for study: they stay yours)"""
import sys, os, struct
import numpy as np

def be32(b, o): return struct.unpack_from('>I', b, o)[0]

def tracks(d):
    imge, key = {}, {}
    o = 0; out = {}
    while o + 12 <= len(d):
        typ = d[o:o+4]; ln = be32(d, o+4)
        if ln < 12: break
        body = o + 12
        if typ == b'IMGE':
            cyl, side = be32(d, body), be32(d, body+4)
            imge[(cyl, side)] = body; key[(cyl, side)] = be32(d, body+52)
        if typ == b'DATA':
            dl = be32(d, body); k = be32(d, body+12)
            for t, kk in key.items():
                if kk == k: out[t] = (imge[t], o + ln, dl)
            o += dl
        o += ln
    return out

def track_bits(d, ib, eo, en):
    blocks = be32(d, ib + 40)
    ext = d[eo:eo+en]
    bits = []; prev = 0
    for bi in range(blocks):
        bd = bi * 32
        gapbits = be32(ext, bd+4); flags = be32(ext, bd+20); p = be32(ext, bd+28)
        while True:
            head = ext[p]; p += 1
            typ, w = head & 31, head >> 5
            if typ == 0: break
            size = int.from_bytes(ext[p:p+w], 'big'); p += w
            nbits = size if flags & 4 else size * 8
            c = ext[p:p+(nbits+7)//8]; p += (nbits+7)//8
            b = np.unpackbits(np.frombuffer(c, np.uint8))[:nbits]
            if typ in (1, 4):
                bits.append(b)
                if nbits: prev = int(b[-1])
            elif typ == 2:
                o = np.empty(2*nbits, np.uint8)
                o[1::2] = b
                pv = np.concatenate(([prev], b[:-1]))
                o[0::2] = (pv == 0) & (b == 0)
                bits.append(o)
                if nbits: prev = int(b[-1])
        g = np.zeros(gapbits - gapbits % 2, np.uint8); g[0::2] = 1
        bits.append(g); prev = 0
    return np.concatenate(bits) if bits else np.zeros(0, np.uint8)

def words(bits):
    # 16-bit value starting at every bit position (wrap)
    n = len(bits)
    ext = np.concatenate((bits, bits[:16]))
    v = np.zeros(n, np.uint32)
    for k in range(16): v = (v << 1) | ext[k:k+n]
    return v

def raw_words(bits, start, count):
    ext = np.concatenate((bits, bits))
    seg = ext[start:start+16*count]
    return [int(''.join(map(str, seg[16*k:16*k+16])), 2) for k in range(count)]

def sos_track(bits):
    if len(bits) < 1000: return None
    w = words(bits); n = len(bits)
    idx = [int(i) for i in np.nonzero(w == 0x4489)[0]]
    for i in idx:
        j = i + 16
        if int(w[j % n]) == 0x4489: j += 16
        nl = 1539
        ws = raw_words(bits, j, nl*4)
        L = [(ws[2*k] << 16 | ws[2*k+1]) & 0x55555555 for k in range(2*nl)]
        data = [(L[k] | (L[nl+k] << 1)) & 0xffffffff for k in range(nl)]
        if data[0] == 0x534f5336:
            s = (-data[0] + data[1] - data[2] - sum(data[3:])) & 0xffffffff
            return data[1], data[2], b''.join(struct.pack('>I', x) for x in data[3:]), s == 0
    return None

def disk_tracks(path):
    d = open(path, 'rb').read(); tr = tracks(d); out = {}
    for (cyl, side), (ib, eo, en) in tr.items():
        b = track_bits(d, ib, eo, en)
        r = sos_track(b)
        if r: out[r[1]] = r[2]          # keyed by the track number written in the track
    return out


def files(T):
    t = {k & 0xFFFF: v for k, v in T.items()}[2]   # the directory: track 2
    n = struct.unpack('>H', t[26:28])[0]
    out = []
    for i in range(n):
        o = 32 + 32 * i
        e = t[o:o+32]
        name = e[:16].split(b'\0')[0].decode('latin-1')
        trk, blk, size = e[26], e[27], struct.unpack('>I', e[28:32])[0]
        out.append((name, trk, blk, size))
    return out

def read_file(T, trk, blk, size):
    hi = {k & 0xFFFF: v for k, v in T.items()}
    data = bytearray()
    while len(data) < size:
        if trk not in hi: raise ValueError('missing track %d' % trk)
        b = hi[trk][blk*512:blk*512+512]
        data += b[:510]
        trk, blk = b[510], b[511]
    return bytes(data[:size])

if __name__ == '__main__':
    T = disk_tracks(sys.argv[1])
    F = files(T)
    for name, trk, blk, size in F:
        print('%-16s track %3d block %2d %8d bytes' % (name, trk, blk, size))
    print('%d files' % len(F))
    if len(sys.argv) > 2:
        os.makedirs(sys.argv[2], exist_ok=True)
        for name, trk, blk, size in F:
            open(os.path.join(sys.argv[2], name.replace('/', '_')), 'wb').write(read_file(T, trk, blk, size))
