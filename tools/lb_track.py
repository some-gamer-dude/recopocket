"""Last Blade sound driver track decoder.
usage: lb_track.py z80ram.bin start_addr [max_events]
Stream grammar (derived from the driver code; MSB-first bit stream, bit reader at Z80 0x048F):
  event      := f(1) dur [note | command]
  dur        := '1'                      repeat the stored value (stored duration register)
              | '00' v(4)                store 4-bit value
              | '01' v(8)                store 8-bit value                      (routine 0x0479)
  f = 0      : note event (routine 0x032E)
      vol(2)  bit0 clear: hi(3) read; bit1 clear: lo(4) read; value 3 keeps both
      same(1) 1 = reuse the previous note nibble, 0 = note(4) follows (0 = rest)
      gate    coded like dur (separate stored register)
  f = 1      : command event: op(4); 0..8 defined, 0xF ends the stream
      op0 v(5) op1 v(4) op2 v(4) op3 v(7)   parameter sets
      op4 v(5)  loop start: discards the rest of the current byte (stream becomes byte aligned), pushes the stream
                position and the pass count (0 = 255 passes, driver value 0xFF = unlimited per routine 0x0441)
      op5       loop end: count 0xFF or remaining passes > 1 -> stream pointer reloaded from the stack, byte aligned;
                otherwise the stack entry is dropped (no alignment)
      op6 v(8)  tempo
      op7 v(11) call: offset = ((v & 7) << 8) | (v >> 3) added to the stream pointer (next unread byte); the current stream
                state (pointer, partial byte, duration register) is saved, the new stream starts byte aligned (routine 0x02D4)
      op8       return: restores the saved stream state; with nothing saved the stream ends (routine 0x02EA)
Wait: the second element of every event is the wait (in duration units) before the next event. Seconds per unit = 1250 / (4 x T x f),
  T = last tempo command value (0x00D4), f = sound CPU interrupt rate (routine 0x024A: accumulator += ticks x 4 x T, one unit per 1250).
Reads follow the driver's own order; semantic names beyond the field widths are not verified."""
import sys

OPW = {0: 5, 1: 4, 2: 4, 3: 7, 4: 5, 5: 0, 6: 8, 7: 11, 8: 0}


class Bits:
    def __init__(self, mem, ptr):
        self.m, self.p, self.buf, self.n = mem, ptr, 0, 0
        self.log = []

    def align(self):
        self.n = 0

    def read(self, n, tag=''):
        v = 0
        for _ in range(n):
            if self.n == 0:
                self.buf, self.n = self.m[self.p], 8
                self.p += 1
            self.n -= 1
            v = v << 1 | (self.buf >> self.n & 1)
        self.log.append((n, v, tag))
        return v


def val(b, store, tag):
    if b.read(1, tag + '.same'):
        return store, True
    if b.read(1, tag + '.len') == 0:
        v = b.read(4, tag)
    else:
        v = b.read(8, tag)
    return v, False


def decode(mem, start, max_events=200, max_reads=100000):
    b = Bits(mem, start)
    stack = []
    calls = []
    dur = gate = 0
    note = 0
    vol_hi = vol_lo = 0
    ev = []
    while len(ev) < max_events and len(b.log) < max_reads:
        f = b.read(1, 'f')
        dur, same = val(b, dur, 'dur')
        if f == 0:
            v = b.read(2, 'vol')
            if v != 3:
                if not v & 1:
                    vol_hi = b.read(3, 'vol.hi')
                if not v & 2:
                    vol_lo = b.read(4, 'vol.lo')
            if b.read(1, 'note.same') == 0:
                note = b.read(4, 'note')
            gate, _ = val(b, gate, 'gate')
            ev.append(('note', dur, note, vol_hi, vol_lo, gate))
        else:
            if same:                    # command event with a repeated duration: no wait, stored duration cleared (routine 0x0309)
                dur = 0
            op = b.read(4, 'op')
            if op == 0xF:
                ev.append(('end', dur))
                break
            if op not in OPW:
                ev.append(('op?%d' % op, dur))
                break
            arg = b.read(OPW[op], 'arg') if OPW[op] else None
            ev.append(('op%d' % op, dur, arg))
            if op == 4:
                b.align()
                stack.append([b.p, arg if arg else 0xFF])
            elif op == 5 and stack:
                top = stack[-1]
                if top[1] == 0xFF:
                    b.p = top[0]; b.align()
                elif top[1] - 1 == 0:
                    stack.pop()
                else:
                    top[1] -= 1
                    b.p = top[0]; b.align()
            elif op == 7:
                calls.append((b.p, b.buf, b.n, dur))
                b.p += ((arg & 7) << 8) | (arg >> 3)
                b.n = 0
                dur = 0
            elif op == 8:
                if not calls:
                    break
                b.p, b.buf, b.n, dur = calls.pop()
    return ev, b


if __name__ == '__main__':
    mem = open(sys.argv[1], 'rb').read()
    start = int(sys.argv[2], 0)
    ev, b = decode(mem, start, int(sys.argv[3]) if len(sys.argv) > 3 else 200)
    for i, e in enumerate(ev):
        print(i, e)
