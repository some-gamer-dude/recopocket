"""Compares the track decoder (lb_track.py) with the bit-field reads the cartridge's own driver performed (z80_trace log).
usage: lb_track_diff.py trace.txt z80ram.bin ch:start [ch:start ...]"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lb_track

trace, ram = sys.argv[1], open(sys.argv[2], 'rb').read()
reads = {}
starts = {}
ends = {}
for l in open(trace):
    p = l.split()
    if p[1] == 'S' and int(p[2]) in (0, 1, 2):
        c = int(p[2])
        if c in starts:
            ends.setdefault(c, int(p[0]))      # next track start on this channel ends the comparison window
        else:
            starts[c] = int(p[0])
    if p[1] == 'B':
        iy = int(p[5], 16)
        ch = (iy - 0xE5) // 0x20 if iy >= 0xE5 else -1
        reads.setdefault(ch, []).append((int(p[0]), int(p[2]), int(p[3], 16), int(p[4]), iy))
tot_match = tot = 0
for arg in sys.argv[3:]:
    ch, st = arg.split(':')
    ch, st = int(ch), int(st, 0)
    ev, b = lb_track.decode(ram, st, 100000, 8000)
    mine = [(n, v) for n, v, t in b.log]
    seq = [(r[1], r[3]) for r in reads.get(ch, []) if starts.get(ch, 0) <= r[0] < ends.get(ch, 1 << 62)]
    n = 0
    while n < min(len(mine), len(seq)) and mine[n] == seq[n]:
        n += 1
    print('channel %d start 0x%04X: decoder reads %d, driver reads %d, identical prefix %d' % (ch, st, len(mine), len(seq), n))
    if n < min(len(mine), len(seq)):
        print('  first difference at read %d: decoder %s driver %s' % (n, mine[n], seq[n]))
    tot += min(len(mine), len(seq))
    tot_match += n
print('matched %d of %d compared reads' % (tot_match, tot))
