"""Z80 recursive disassembler.
usage: z80dis.py image.bin load_addr entry[,entry...] [out.asm]
Follows jumps, calls and relative branches from the entry points; bytes never reached as code are emitted as db."""
import sys

R = ['B', 'C', 'D', 'E', 'H', 'L', '(HL)', 'A']
RP = ['BC', 'DE', 'HL', 'SP']
RP2 = ['BC', 'DE', 'HL', 'AF']
CC = ['NZ', 'Z', 'NC', 'C', 'PO', 'PE', 'P', 'M']
ALU = ['ADD A,', 'ADC A,', 'SUB ', 'SBC A,', 'AND ', 'XOR ', 'OR ', 'CP ']
ROT = ['RLC', 'RRC', 'RL', 'RR', 'SLA', 'SRA', 'SLL', 'SRL']
BLI = [['LDI', 'CPI', 'INI', 'OUTI'], ['LDD', 'CPD', 'IND', 'OUTD'], ['LDIR', 'CPIR', 'INIR', 'OTIR'], ['LDDR', 'CPDR', 'INDR', 'OTDR']]


def hx(v, w=4):
    return ('0x%0' + str(w) + 'X') % v


class Img:
    def __init__(self, data, base):
        self.d = data
        self.base = base

    def u8(self, a):
        i = a - self.base
        return self.d[i] if 0 <= i < len(self.d) else 0

    def u16(self, a):
        return self.u8(a) | self.u8(a + 1) << 8

    def inside(self, a):
        return 0 <= a - self.base < len(self.d)


def s8(v):
    return v - 256 if v & 0x80 else v


def decode(im, a):
    """returns (length, text, kind, target) ; kind in None, 'jp', 'jr', 'call', 'ret', 'jpind', 'halt'; target address or None; cond flag via text."""
    op = im.u8(a)
    p = 1
    idx = None
    if op in (0xDD, 0xFD):
        idx = 'IX' if op == 0xDD else 'IY'
        op = im.u8(a + 1)
        p = 2
        if op in (0xDD, 0xFD, 0xED):
            return 1, 'db ' + hx(im.u8(a), 2), None, None
    if op == 0xED and idx is None:
        return decode_ed(im, a)

    def reg(n, mem_d=None):
        if n == 6:
            if idx:
                return '(%s%+d)' % (idx, s8(im.u8(a + 2)))
            return '(HL)'
        if idx and n in (4, 5):
            return idx + ('H' if n == 4 else 'L')
        return R[n]

    def hl():
        return idx if idx else 'HL'

    def disp():
        return 1 if idx else 0

    x, y, z = op >> 6, (op >> 3) & 7, op & 7
    pp, q = y >> 1, y & 1
    n0 = a + p  # operand start (after prefix+opcode); with index prefix and (IX+d) the displacement byte precedes immediates
    if op == 0xCB:
        if idx:
            d = s8(im.u8(a + 2))
            op2 = im.u8(a + 3)
            x2, y2, z2 = op2 >> 6, (op2 >> 3) & 7, op2 & 7
            m = '(%s%+d)' % (idx, d)
            if x2 == 0:
                t = '%s %s' % (ROT[y2], m)
            else:
                t = '%s %d,%s' % (['', 'BIT', 'RES', 'SET'][x2], y2, m)
            if z2 != 6 and x2 != 1:
                t += ',' + R[z2]
            return 4, t, None, None
        op2 = im.u8(a + 1)
        x2, y2, z2 = op2 >> 6, (op2 >> 3) & 7, op2 & 7
        if x2 == 0:
            t = '%s %s' % (ROT[y2], R[z2])
        else:
            t = '%s %d,%s' % (['', 'BIT', 'RES', 'SET'][x2], y2, R[z2])
        return 2, t, None, None
    if x == 0:
        if z == 0:
            if y == 0:
                return p, 'NOP', None, None
            if y == 1:
                return p, "EX AF,AF'", None, None
            d = s8(im.u8(n0))
            t = (a + p + 1 + d) & 0xFFFF
            if y == 2:
                return p + 1, 'DJNZ %s' % hx(t), 'jr', t
            if y == 3:
                return p + 1, 'JR %s' % hx(t), 'jmp', t
            return p + 1, 'JR %s,%s' % (CC[y - 4], hx(t)), 'jr', t
        if z == 1:
            if q == 0:
                r = hl() if pp == 2 else RP[pp]
                return p + 2, 'LD %s,%s' % (r, hx(im.u16(n0))), None, None
            r = hl() if pp == 2 else RP[pp]
            return p, 'ADD %s,%s' % (hl(), r), None, None
        if z == 2:
            if pp == 0:
                return p, ('LD (BC),A' if q == 0 else 'LD A,(BC)'), None, None
            if pp == 1:
                return p, ('LD (DE),A' if q == 0 else 'LD A,(DE)'), None, None
            nn = hx(im.u16(n0))
            if pp == 2:
                return p + 2, ('LD (%s),%s' % (nn, hl()) if q == 0 else 'LD %s,(%s)' % (hl(), nn)), None, None
            return p + 2, ('LD (%s),A' % nn if q == 0 else 'LD A,(%s)' % nn), None, None
        if z == 3:
            r = hl() if pp == 2 else RP[pp]
            return p, ('INC ' if q == 0 else 'DEC ') + r, None, None
        if z in (4, 5):
            n = 1 + disp() if y == 6 else 0
            return p + (1 if (idx and y == 6) else 0), ('INC ' if z == 4 else 'DEC ') + reg(y), None, None
        if z == 6:
            if idx and y == 6:
                return p + 2, 'LD %s,%s' % (reg(6), hx(im.u8(a + 3), 2)), None, None
            return p + 1, 'LD %s,%s' % (reg(y), hx(im.u8(n0), 2)), None, None
        return p, ['RLCA', 'RRCA', 'RLA', 'RRA', 'DAA', 'CPL', 'SCF', 'CCF'][y], None, None
    if x == 1:
        if y == 6 and z == 6:
            return p, 'HALT', 'halt', None
        ln = p + (1 if idx and (y == 6 or z == 6) else 0)
        if idx and (y == 6 or z == 6):
            # with (IX+d) the other operand is the plain register
            a1 = '(%s%+d)' % (idx, s8(im.u8(a + 2))) if y == 6 else R[y]
            a2 = '(%s%+d)' % (idx, s8(im.u8(a + 2))) if z == 6 else R[z]
            return ln, 'LD %s,%s' % (a1, a2), None, None
        return ln, 'LD %s,%s' % (reg(y), reg(z)), None, None
    if x == 2:
        ln = p + (1 if idx and z == 6 else 0)
        return ln, ALU[y] + reg(z), None, None
    # x == 3
    if z == 0:
        return p, 'RET ' + CC[y], 'retc', None
    if z == 1:
        if q == 0:
            return p, 'POP ' + (hl() if pp == 2 else RP2[pp]), None, None
        if pp == 0:
            return p, 'RET', 'ret', None
        if pp == 1:
            return p, 'EXX', None, None
        if pp == 2:
            return p, 'JP (%s)' % hl(), 'jpind', None
        return p, 'LD SP,%s' % hl(), None, None
    if z == 2:
        t = im.u16(n0)
        return p + 2, 'JP %s,%s' % (CC[y], hx(t)), 'jr', t
    if z == 3:
        if y == 0:
            t = im.u16(n0)
            return p + 2, 'JP %s' % hx(t), 'jmp', t
        if y == 2:
            return p + 1, 'OUT (%s),A' % hx(im.u8(n0), 2), None, None
        if y == 3:
            return p + 1, 'IN A,(%s)' % hx(im.u8(n0), 2), None, None
        if y == 4:
            return p, 'EX (SP),%s' % hl(), None, None
        if y == 5:
            return p, 'EX DE,HL', None, None
        if y == 6:
            return p, 'DI', None, None
        return p, 'EI', None, None
    if z == 4:
        t = im.u16(n0)
        return p + 2, 'CALL %s,%s' % (CC[y], hx(t)), 'callc', t
    if z == 5:
        if q == 0:
            return p, 'PUSH ' + (hl() if pp == 2 else RP2[pp]), None, None
        t = im.u16(n0)
        return p + 2, 'CALL %s' % hx(t), 'call', t
    if z == 6:
        return p + 1, ALU[y] + hx(im.u8(n0), 2), None, None
    return p, 'RST %s' % hx(y * 8, 2), 'rst', y * 8


def decode_ed(im, a):
    op = im.u8(a + 1)
    x, y, z = op >> 6, (op >> 3) & 7, op & 7
    pp, q = y >> 1, y & 1
    if x == 1:
        if z == 0:
            return 2, 'IN %s,(C)' % ('F' if y == 6 else R[y]), None, None
        if z == 1:
            return 2, 'OUT (C),%s' % ('0' if y == 6 else R[y]), None, None
        if z == 2:
            return 2, ('SBC' if q == 0 else 'ADC') + ' HL,' + RP[pp], None, None
        if z == 3:
            nn = hx(im.u16(a + 2))
            return 4, ('LD (%s),%s' % (nn, RP[pp]) if q == 0 else 'LD %s,(%s)' % (RP[pp], nn)), None, None
        if z == 4:
            return 2, 'NEG', None, None
        if z == 5:
            return 2, 'RETN' if y != 1 else 'RETI', 'ret', None
        if z == 6:
            return 2, 'IM %d' % [0, 0, 1, 2, 0, 0, 1, 2][y], None, None
        return 2, ['LD I,A', 'LD R,A', 'LD A,I', 'LD A,R', 'RRD', 'RLD', 'NOP', 'NOP'][y], None, None
    if x == 2 and y >= 4 and z < 4:
        return 2, BLI[y - 4][z], None, None
    return 2, 'db 0xED,%s' % hx(op, 2), None, None


def run(data, base, entries, out):
    im = Img(data, base)
    code = {}
    labels = set(entries[:3])      # only the first three entry points are labelled as entries; the rest (e.g. execution coverage) just seed the traversal
    work = list(entries)
    while work:
        a = work.pop()
        while im.inside(a) and a not in code:
            ln, txt, kind, tgt = decode(im, a)
            code[a] = (ln, txt, kind, tgt)
            if tgt is not None and kind in ('jmp', 'jr', 'call', 'callc'):
                labels.add(tgt)
                if im.inside(tgt):
                    work.append(tgt)
            if kind == 'rst':
                labels.add(tgt)
                if im.inside(tgt):
                    work.append(tgt)
            if kind in ('jmp', 'ret', 'jpind', 'halt'):
                break
            a += ln
    lines = []
    a = base
    end = base + len(data)
    while a < end:
        if a in code:
            ln, txt, kind, tgt = code[a]
            raw = ' '.join('%02X' % im.u8(a + i) for i in range(ln))
            if a in labels:
                lines.append('L_%04X:' % a)
            t = txt
            if tgt is not None:
                t = t.replace(hx(tgt), 'L_%04X' % tgt) if tgt in labels else t
            lines.append('    %-28s ; %04X  %s' % (t, a, raw))
            a += ln
        else:
            b = a
            while b < end and b not in code and b - a < 16:
                b += 1
            if a in labels:
                lines.append('L_%04X:' % a)
            lines.append('    db %-40s ; %04X' % (', '.join(hx(im.u8(i), 2) for i in range(a, b)), a))
            a = b
    open(out, 'w').write('\n'.join(lines) + '\n')
    return len(code), len(labels)


if __name__ == '__main__':
    data = open(sys.argv[1], 'rb').read()
    base = int(sys.argv[2], 0)
    entries = [int(x, 0) for x in sys.argv[3].split(',')]
    out = sys.argv[4] if len(sys.argv) > 4 else sys.argv[1] + '.asm'
    n, l = run(data, base, entries, out)
    print('instructions', n, 'labels', l, '->', out)
