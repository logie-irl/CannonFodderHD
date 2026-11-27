#!/usr/bin/env python3
"""A 68000 instruction decoder (MC68000 only, as on the A500).

decode(mem, pc) -> Insn or None (illegal / not decodable). `mem` is a bytes-like
object addressed from 0; pc is a byte offset in it. Each Insn carries:
  size        bytes taken by the instruction
  op          mnemonic ('move', 'add', 'bcc' ...), cc for conditional ones
  sz          'b' / 'w' / 'l' or None
  ops         operands: tuples, see EA below
  flow        None, or one of 'jump' (bra/jmp: no fall through), 'branch'
              (bcc/dbcc: falls through too), 'call' (bsr/jsr), 'ret'
              (rts/rte/rtr), 'stop' (illegal/trap without return path)
  target      the branch/call target when it is known statically (absolute pc)

Operand tuples (EA):
  ('d', n) ('a', n) ('ind', n) ('postinc', n) ('predec', n)
  ('disp', n, d16)  ('idx', n, d8, xreg, xlong)  xreg = ('d'|'a', n)
  ('absw', addr) ('absl', addr) ('pcdisp', target) ('pcidx', base, d8, xreg, xlong)
  ('imm', value) ('regs', mask, predec)  ('ccr',) ('sr',) ('usp',) ('label', target)
"""
import struct

CC = ['t', 'f', 'hi', 'ls', 'cc', 'cs', 'ne', 'eq', 'vc', 'vs', 'pl', 'mi', 'ge', 'lt', 'gt', 'le']
SZ2 = {0: 'b', 1: 'w', 2: 'l'}


class Insn:
    __slots__ = ('pc', 'size', 'op', 'sz', 'ops', 'flow', 'target', 'cc')

    def __init__(self, pc):
        self.pc, self.size, self.op, self.sz, self.ops = pc, 2, None, None, []
        self.flow, self.target, self.cc = None, None, None

    def __repr__(self):
        return '%06x  %s' % (self.pc, fmt(self))


class Bad(Exception):
    pass


class R:
    """Reads extension words after the opcode."""

    def __init__(self, mem, pc):
        self.mem, self.pc, self.p = mem, pc, pc + 2

    def w(self):
        if self.p + 2 > len(self.mem):
            raise Bad()
        v = struct.unpack_from('>H', self.mem, self.p)[0]
        self.p += 2
        return v

    def sw(self):
        v = self.w()
        return v - 0x10000 if v & 0x8000 else v

    def l(self):
        return self.w() << 16 | self.w()


def ext_index(r, base):
    e = r.w()
    if e & 0x0700:                       # 68020 full/scale bits: not a 68000 brief extension
        raise Bad()
    xreg = ('a' if e & 0x8000 else 'd', (e >> 12) & 7)
    d8 = e & 0xFF
    if d8 & 0x80:
        d8 -= 0x100
    return d8, xreg, bool(e & 0x0800)


def ea(r, mode, reg, sz, allow):
    """Decode an effective address. `allow` is a string of permitted classes:
    d a m (memory: ind/postinc/predec/disp/idx/abs) p (pc-relative) i (immediate)."""
    if mode == 0:
        if 'd' not in allow: raise Bad()
        return ('d', reg)
    if mode == 1:
        if 'a' not in allow: raise Bad()
        return ('a', reg)
    memok = 'm' in allow
    if mode in (2, 5, 6) and not (memok or 'c' in allow): raise Bad()
    if mode == 3 and not (memok or '+' in allow): raise Bad()
    if mode == 4 and not (memok or '-' in allow): raise Bad()
    if mode == 2: return ('ind', reg)
    if mode == 3: return ('postinc', reg)
    if mode == 4: return ('predec', reg)
    if mode == 5: return ('disp', reg, r.sw())
    if mode == 6:
        d8, x, xl = ext_index(r, None)
        return ('idx', reg, d8, x, xl)
    if reg == 0:
        if 'm' not in allow and 'c' not in allow: raise Bad()
        v = r.sw()
        return ('absw', v & 0xFFFFFFFF)
    if reg == 1:
        if 'm' not in allow and 'c' not in allow: raise Bad()
        return ('absl', r.l())
    if reg == 2:
        if 'p' not in allow: raise Bad()
        base = r.p
        return ('pcdisp', base + r.sw())
    if reg == 3:
        if 'p' not in allow: raise Bad()
        base = r.p
        d8, x, xl = ext_index(r, None)
        return ('pcidx', base, d8, x, xl)
    if reg == 4:
        if 'i' not in allow: raise Bad()
        if sz == 'b': return ('imm', r.w() & 0xFF)
        if sz == 'w': return ('imm', r.w())
        return ('imm', r.l())
    raise Bad()


# addressing-mode classes
ALL = 'damp i'.replace(' ', '')       # any source
DATA = 'dmpi'                          # data (no An)
ALT = 'dam'                            # alterable (incl. An)
DALT = 'dm'                            # data alterable
MALT = 'm'                             # memory alterable
CTRL = 'cp'                            # control (+pc)
CTRLA = 'c'                            # control alterable


def decode(mem, pc):
    try:
        return _decode(mem, pc)
    except Bad:
        return None
    except (IndexError, struct.error):
        return None


def _decode(mem, pc):
    if pc + 2 > len(mem) or pc & 1:
        return None
    r = R(mem, pc)
    op = struct.unpack_from('>H', mem, pc)[0]
    i = Insn(pc)
    hi = op >> 12
    mode, reg = (op >> 3) & 7, op & 7
    dreg = (op >> 9) & 7
    szf = (op >> 6) & 3

    def done(name, sz=None, *ops, flow=None, target=None, cc=None):
        i.op, i.sz, i.ops, i.flow, i.target, i.cc = name, sz, list(ops), flow, target, cc
        i.size = r.p - pc
        return i

    if hi == 0:
        if op & 0x0100 and mode == 1:                      # movep
            sz = 'l' if op & 0x40 else 'w'
            d = ('disp', reg, r.sw())
            if op & 0x80: return done('movep', sz, ('d', dreg), d)
            return done('movep', sz, d, ('d', dreg))
        if op & 0x0100:                                    # btst/bchg/bclr/bset Dn,<ea>
            t = ['btst', 'bchg', 'bclr', 'bset'][szf]
            dst = ea(r, mode, reg, 'b', 'dmpi' if t == 'btst' else 'dm')
            return done(t, 'l' if mode == 0 else 'b', ('d', dreg), dst)
        if dreg == 4:                                      # btst.. #imm
            t = ['btst', 'bchg', 'bclr', 'bset'][szf]
            n = r.w()
            if n & 0xFF00: raise Bad()
            dst = ea(r, mode, reg, 'b', 'dmp' if t == 'btst' else 'dm')
            return done(t, 'l' if mode == 0 else 'b', ('imm', n), dst)
        names = {0: 'ori', 1: 'andi', 2: 'subi', 3: 'addi', 5: 'eori', 6: 'cmpi'}
        if dreg not in names or szf == 3: raise Bad()
        name = names[dreg]
        sz = SZ2[szf]
        if op & 0x3F == 0x3C and name in ('ori', 'andi', 'eori'):
            v = r.w()
            if sz == 'b': return done(name, 'b', ('imm', v & 0xFF), ('ccr',))
            if sz == 'w': return done(name, 'w', ('imm', v), ('sr',))
            raise Bad()
        imm = ea(r, 7, 4, sz, 'i')
        dst = ea(r, mode, reg, sz, 'dmp' if name == 'cmpi' and False else 'dm')
        return done(name, sz, imm, dst)

    if hi in (1, 2, 3):                                    # move / movea
        sz = {1: 'b', 3: 'w', 2: 'l'}[hi]
        src = ea(r, mode, reg, sz, 'dmpi' + ('a' if sz != 'b' else ''))
        dm, dr = (op >> 6) & 7, dreg
        if dm == 1:
            if sz == 'b': raise Bad()
            return done('movea', sz, src, ('a', dr))
        dst = ea(r, dm, dr, sz, 'dm')
        return done('move', sz, src, dst)

    if hi == 4:
        if op == 0x4E71: return done('nop')
        if op == 0x4E75: return done('rts', flow='ret')
        if op == 0x4E73: return done('rte', flow='ret')
        if op == 0x4E77: return done('rtr', flow='ret')
        if op == 0x4E70: return done('reset')
        if op == 0x4E76: return done('trapv')
        if op == 0x4E72: return done('stop', None, ('imm', r.w()))
        if op == 0x4AFC: return done('illegal', flow='stop')
        if op & 0xFFF0 == 0x4E40: return done('trap', None, ('imm', op & 15))
        if op & 0xFFF8 == 0x4E50: return done('link', None, ('a', reg), ('imm', r.sw()))
        if op & 0xFFF8 == 0x4E58: return done('unlk', None, ('a', reg))
        if op & 0xFFF8 == 0x4E60: return done('move', 'l', ('a', reg), ('usp',))
        if op & 0xFFF8 == 0x4E68: return done('move', 'l', ('usp',), ('a', reg))
        if op & 0xFFC0 == 0x4E80:
            t = ea(r, mode, reg, None, 'cp')
            return done('jsr', None, t, flow='call', target=static_target(t))
        if op & 0xFFC0 == 0x4EC0:
            t = ea(r, mode, reg, None, 'cp')
            return done('jmp', None, t, flow='jump', target=static_target(t))
        if op & 0xF1C0 == 0x41C0:
            return done('lea', 'l', ea(r, mode, reg, None, 'cp'), ('a', dreg))
        if op & 0xF1C0 == 0x4180:
            return done('chk', 'w', ea(r, mode, reg, 'w', 'dmpi'), ('d', dreg))
        if op & 0xFFC0 == 0x4840:
            if mode == 0: return done('swap', 'w', ('d', reg))
            return done('pea', 'l', ea(r, mode, reg, None, 'cp'))
        if op & 0xFFB8 == 0x4880:
            return done('ext', 'l' if op & 0x40 else 'w', ('d', reg))
        if op & 0xFB80 == 0x4880:                          # movem
            sz = 'l' if op & 0x40 else 'w'
            mask = r.w()
            if op & 0x0400:                                # mem -> regs
                src = ea(r, mode, reg, sz, 'cp+')
                return done('movem', sz, src, ('regs', mask, False))
            dst = ea(r, mode, reg, sz, 'c-')
            return done('movem', sz, ('regs', mask, mode == 4), dst)
        if op & 0xFFC0 == 0x40C0: return done('move', 'w', ('sr',), ea(r, mode, reg, 'w', 'dm'))
        if op & 0xFFC0 == 0x44C0: return done('move', 'w', ea(r, mode, reg, 'w', 'dmpi'), ('ccr',))
        if op & 0xFFC0 == 0x46C0: return done('move', 'w', ea(r, mode, reg, 'w', 'dmpi'), ('sr',))
        if op & 0xFFC0 == 0x4800: return done('nbcd', 'b', ea(r, mode, reg, 'b', 'dm'))
        if op & 0xFFC0 == 0x4AC0: return done('tas', 'b', ea(r, mode, reg, 'b', 'dm'))
        if szf != 3:
            sz = SZ2[szf]
            n = {0x4000: 'negx', 0x4200: 'clr', 0x4400: 'neg', 0x4600: 'not', 0x4A00: 'tst'}.get(op & 0xFF00)
            if n:
                return done(n, sz, ea(r, mode, reg, sz, 'dm'))
        raise Bad()

    if hi == 5:
        if szf == 3:
            cc = CC[(op >> 8) & 15]
            if mode == 1:
                t = r.p + r.sw()
                return done('db', 'w', ('d', reg), ('label', t), flow='branch', target=t, cc=cc)
            return done('s', 'b', ea(r, mode, reg, 'b', 'dm'), cc=cc)
        q = dreg or 8
        sz = SZ2[szf]
        if mode == 1 and sz == 'b': raise Bad()
        return done('subq' if op & 0x100 else 'addq', sz, ('imm', q), ea(r, mode, reg, sz, 'dam'))

    if hi == 6:
        cc = (op >> 8) & 15
        d = op & 0xFF
        base = r.p
        if d == 0: d = r.sw()
        elif d & 0x80: d -= 0x100
        t = base + d
        if cc == 0: return done('bra', None, ('label', t), flow='jump', target=t)
        if cc == 1: return done('bsr', None, ('label', t), flow='call', target=t)
        return done('b', None, ('label', t), flow='branch', target=t, cc=CC[cc])

    if hi == 7:
        if op & 0x100: raise Bad()
        v = op & 0xFF
        return done('moveq', 'l', ('imm', v - 0x100 if v & 0x80 else v), ('d', dreg))

    if hi in (8, 0xC):
        if szf == 3:                                       # divu/divs mulu/muls
            n = ('divs' if op & 0x100 else 'divu') if hi == 8 else ('muls' if op & 0x100 else 'mulu')
            return done(n, 'w', ea(r, mode, reg, 'w', 'dmpi'), ('d', dreg))
        if op & 0x1F0 == 0x100:                            # sbcd / abcd
            n = 'sbcd' if hi == 8 else 'abcd'
            if op & 8: return done(n, 'b', ('predec', reg), ('predec', dreg))
            return done(n, 'b', ('d', reg), ('d', dreg))
        if hi == 0xC and op & 0x1F8 in (0x140, 0x148, 0x188):   # exg
            m = op & 0x1F8
            if m == 0x140: return done('exg', 'l', ('d', dreg), ('d', reg))
            if m == 0x148: return done('exg', 'l', ('a', dreg), ('a', reg))
            return done('exg', 'l', ('d', dreg), ('a', reg))
        n = 'or' if hi == 8 else 'and'
        sz = SZ2[szf]
        if op & 0x100:
            return done(n, sz, ('d', dreg), ea(r, mode, reg, sz, 'm'))
        return done(n, sz, ea(r, mode, reg, sz, 'dmpi'), ('d', dreg))

    if hi in (9, 0xD):
        n = 'sub' if hi == 9 else 'add'
        if szf == 3:                                       # suba / adda
            sz = 'l' if op & 0x100 else 'w'
            return done(n + 'a', sz, ea(r, mode, reg, sz, 'dampi'), ('a', dreg))
        sz = SZ2[szf]
        if op & 0x130 == 0x100:                            # subx / addx
            if op & 8: return done(n + 'x', sz, ('predec', reg), ('predec', dreg))
            return done(n + 'x', sz, ('d', reg), ('d', dreg))
        if op & 0x100:
            return done(n, sz, ('d', dreg), ea(r, mode, reg, sz, 'm'))
        return done(n, sz, ea(r, mode, reg, sz, 'dpmi' + ('a' if sz != 'b' else '')), ('d', dreg))

    if hi == 0xB:
        if szf == 3:
            sz = 'l' if op & 0x100 else 'w'
            return done('cmpa', sz, ea(r, mode, reg, sz, 'dampi'), ('a', dreg))
        sz = SZ2[szf]
        if op & 0x100:
            if mode == 1: return done('cmpm', sz, ('postinc', reg), ('postinc', dreg))
            return done('eor', sz, ('d', dreg), ea(r, mode, reg, sz, 'dm'))
        return done('cmp', sz, ea(r, mode, reg, sz, 'dmpi' + ('a' if sz != 'b' else '')), ('d', dreg))

    if hi == 0xE:
        kinds = ['as', 'ls', 'rox', 'ro']
        if szf == 3:                                       # memory shift by 1
            if op & 0x0800: raise Bad()
            k = kinds[(op >> 9) & 3]
            return done(k + ('l' if op & 0x100 else 'r'), 'w', ea(r, mode, reg, 'w', 'm'))
        k = kinds[(op >> 3) & 3]
        sz = SZ2[szf]
        name = k + ('l' if op & 0x100 else 'r')
        if op & 0x20: return done(name, sz, ('d', dreg), ('d', reg))
        return done(name, sz, ('imm', dreg or 8), ('d', reg))

    if hi == 0xA: return done('linea', None, ('imm', op), flow='stop')
    if hi == 0xF: return done('linef', None, ('imm', op), flow='stop')
    raise Bad()


def static_target(t):
    if t[0] == 'pcdisp': return t[1]
    if t[0] == 'absl': return ('abs', t[1])
    return None


def fmt_ea(e):
    k = e[0]
    if k == 'd': return 'd%d' % e[1]
    if k == 'a': return 'a%d' % e[1] if e[1] != 7 else 'sp'
    if k == 'ind': return '(%s)' % fmt_ea(('a', e[1]))
    if k == 'postinc': return '(%s)+' % fmt_ea(('a', e[1]))
    if k == 'predec': return '-(%s)' % fmt_ea(('a', e[1]))
    if k == 'disp': return '%d(%s)' % (e[2], fmt_ea(('a', e[1])))
    if k == 'idx': return '%d(%s,%s.%s)' % (e[2], fmt_ea(('a', e[1])), fmt_ea(e[3]), 'l' if e[4] else 'w')
    if k == 'absw': return '$%x.w' % (e[1] & 0xFFFF)
    if k == 'absl': return '$%x' % e[1]
    if k == 'pcdisp': return 'L%06x(pc)' % e[1]
    if k == 'pcidx': return 'L%06x(pc,%s.%s)' % (e[1] + e[2], fmt_ea(e[3]), 'l' if e[4] else 'w')
    if k == 'imm': return '#%s' % (('$%x' % e[1]) if e[1] >= 10 or e[1] < 0 else e[1])
    if k == 'label': return 'L%06x' % e[1]
    if k == 'regs':
        mask, pre = e[1], e[2]
        if pre: mask = int('{:016b}'.format(mask)[::-1], 2)
        names = ['d%d' % n for n in range(8)] + ['a%d' % n for n in range(8)]
        return '/'.join(names[n] for n in range(16) if mask >> n & 1) or '0'
    return k


def fmt(i):
    name = i.op + (i.cc or '')
    if i.op == 'b' and i.cc: name = 'b' + i.cc
    if i.op == 'db': name = 'db' + i.cc
    if i.op == 's': name = 's' + i.cc
    if i.sz and i.op not in ('b', 'bra', 'bsr', 'jsr', 'jmp', 'lea', 'pea', 'moveq', 'db'):
        name += '.' + i.sz
    return '%-10s%s' % (name, ','.join(fmt_ea(e) for e in i.ops))
