"""Analyses a pair of link event tapes (tools/link_nav.c REC files) to reconcile byte counts.

Usage: python build/scratch/wp02/analyse_streams.py REC_A REC_B

Each tape records:
  T <line> <byte>          a data byte transmitted by this console
  R <line> <tag> <value>   a frame received by this console
  B <frame> <buttons>      the input state of a frame

The analysis reconciles, in both directions:
  - the data bytes one console transmitted against the data bytes the peer received,
  - the /RTS line messages against the peer's received line messages,
and it reports exactly which bytes are unmatched and at which video line they were
transmitted, so that a difference can be attributed to a termination boundary rather
than merely asserted to be one.
"""
import sys


def read(path):
    tx, rx = [], []
    last_line = 0
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if not p:
                continue
            if p[0] == 'T':
                tx.append((int(p[1]), int(p[2])))
            elif p[0] == 'R':
                rx.append((int(p[1]), int(p[2]), int(p[3])))
            elif p[0] == 'B':
                last_line = int(p[1]) * 199
    return tx, rx, last_line


def line_of(entries):
    return entries[-1][0] if entries else -1


def main():
    a_tx, a_rx, a_end = read(sys.argv[1])
    b_tx, b_rx, b_end = read(sys.argv[2])

    a_bytes = [(l, v) for l, v in a_tx]
    b_bytes = [(l, v) for l, v in b_tx]
    a_data_rx = [(l, v) for l, t, v in a_rx if t == 0]
    b_data_rx = [(l, v) for l, t, v in b_rx if t == 0]
    a_line_rx = [(l, v) for l, t, v in a_rx if t == 1]
    b_line_rx = [(l, v) for l, t, v in b_rx if t == 1]

    print('A: tx %d data byte(s), %d line frame(s); rx %d data byte(s), %d line frame(s); tape ends at line %d'
          % (len(a_bytes), len([1 for _ in a_rx if _[1] == 1]), len(a_data_rx), len(a_line_rx), a_end))
    print('B: tx %d data byte(s), %d line frame(s); rx %d data byte(s), %d line frame(s); tape ends at line %d'
          % (len(b_bytes), len([1 for _ in b_rx if _[1] == 1]), len(b_data_rx), len(b_line_rx), b_end))

    for name, sent, got in (('A->B', a_bytes, b_data_rx), ('B->A', b_bytes, a_data_rx)):
        n = min(len(sent), len(got))
        first = next((i for i in range(n) if sent[i][1] != got[i][1]), None)
        print()
        print('%s: sent %d, received %d, difference %d' % (name, len(sent), len(got), len(sent) - len(got)))
        if first is not None:
            print('  first differing byte at index %d: sent %02X, received %02X' % (first, sent[first][1], got[first][1]))
        else:
            print('  the first %d byte(s) are identical and in the same order' % n)
        if len(sent) > len(got):
            unmatched = sent[len(got):]
            print('  %d byte(s) sent but never received by the peer:' % len(unmatched))
            print('    first unmatched: line %d value %02X' % (unmatched[0][0], unmatched[0][1]))
            print('    last  unmatched: line %d value %02X' % (unmatched[-1][0], unmatched[-1][1]))
            lo = min(u[0] for u in unmatched)
            hi = max(u[0] for u in unmatched)
            print('    unmatched video lines span %d..%d' % (lo, hi))
            peer_last = line_of(got)
            print('    the peer\'s last received byte was at line %d' % peer_last)
            if lo > peer_last:
                print('    => every unmatched byte was transmitted AFTER the peer stopped receiving:')
                print('       the difference lies beyond the receiver\'s termination boundary.')
            else:
                print('    => some unmatched bytes were transmitted while the peer was still receiving:')
                print('       this is NOT explained by a termination boundary.')
        elif len(got) > len(sent):
            extra = got[len(sent):]
            print('  %d byte(s) received but never sent by the peer:' % len(extra))
            print('    first extra: line %d value %02X' % (extra[0][0], extra[0][1]))

    print()
    print('line-message (tag 1) frames:')
    print('  A transmitted %d, B received %d' % (len(a_line_rx), len(b_line_rx)))
    print('  B transmitted %d, A received %d' % (len(b_line_rx), len(a_line_rx)))


if __name__ == '__main__':
    main()
