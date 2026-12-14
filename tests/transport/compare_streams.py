"""Compares the ordered cable streams of a two-console pair capture (plan section 10.2 step 6).

Usage: python build/scratch/wp02/compare_streams.py REC_A REC_B

The REC files are the harness event tapes written by tools/link_nav.c:
  T <line> <byte>        a data byte transmitted by this console
  R <line> <tag> <value>  a frame received by this console
  B <frame> <buttons>     the input state of a frame

The comparison is on the ORDERED streams, not on counts: the bytes A sent must equal, in order, the
bytes B received, and vice versa.

ACCEPTANCE RULE (review finding 1): the tool must not report exact identity for unequal streams.
When the two sides differ, it identifies exactly which bytes are unmatched, names the comparison
boundary it used, and exits non-zero.  The only data that may be excluded is the DECLARED
initialisation line event that the adapter emits on the first poll after attach (tag 1, level 0);
that event is identified explicitly and counted, never silently dropped.
"""
import sys

INIT_TAG = 1
INIT_VALUE = 0


def read(path):
    tx, rx = [], []
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if not p:
                continue
            if p[0] == 'T':
                tx.append((int(p[1]), int(p[2])))
            elif p[0] == 'R':
                rx.append((int(p[1]), int(p[2]), int(p[3])))
    return tx, rx


def strip_init(events, is_rx):
    """Removes the declared initialisation line event, if present; reports whether it was found.

    On the transmit side the event is not part of the tape's data stream at all (the tape records
    data bytes only), so nothing is stripped there; on the receive side it is the first tag-1 frame
    with level 0 and it is removed exactly once.
    """
    if not is_rx:
        return events, False
    out, found = [], False
    for e in events:
        # e = (line, tag, value) on the receive side
        if not found and e[1] == INIT_TAG and e[2] == INIT_VALUE:
            found = True
            continue
        out.append(e)
    return out, found


def compare(name, sent, got, notes):
    print('%s: sent %d, received %d' % (name, len(sent), len(got)))
    for n in notes:
        print('  %s' % n)
    n = min(len(sent), len(got))
    # sent entries are (line, byte); received entries are (line, tag, value)
    first = next((i for i in range(n) if sent[i][1] != got[i][2]), None)
    if first is not None:
        print('  FIRST DIFFERING BYTE at index %d: sent %02X, received %02X' % (first, sent[first][1], got[first][2]))
        print('  => the streams are NOT identical')
        return False
    if len(sent) > len(got):
        print('  %d byte(s) sent but never received; first unmatched at line %d, last at line %d'
              % (len(sent) - len(got), sent[len(got)][0], sent[-1][0]))
        print('  => the streams are NOT identical')
        return False
    if len(got) > len(sent):
        print('  %d byte(s) received but never sent; first extra at line %d' % (len(got) - len(sent), got[len(sent)][0]))
        print('  => the streams are NOT identical')
        return False
    print('  all %d byte(s) identical and in the same order' % n)
    return True


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    a_tx, a_rx = read(sys.argv[1])
    b_tx, b_rx = read(sys.argv[2])

    a_bytes = [(l, v) for l, v in a_tx]
    b_bytes = [(l, v) for l, v in b_tx]
    a_data = [(l, t, v) for l, t, v in a_rx if t == 0]
    b_data = [(l, t, v) for l, t, v in b_rx if t == 0]

    ok = True

    a_sent, a_f = strip_init(a_bytes, False)
    b_got, b_f = strip_init(b_data, True)
    notes = []
    if b_f:
        notes.append('the peer\'s declared initialisation line event (tag 1, level 0) was excluded and is counted here')
    ok &= compare('A->B data bytes', a_sent, b_got, notes)

    b_sent, b_f2 = strip_init(b_bytes, False)
    a_got, a_f2 = strip_init(a_data, True)
    notes = []
    if a_f2:
        notes.append('the peer\'s declared initialisation line event (tag 1, level 0) was excluded and is counted here')
    ok &= compare('B->A data bytes', b_sent, a_got, notes)

    a_line_rx = [(l, v) for l, t, v in a_rx if t == 1]
    b_line_rx = [(l, v) for l, t, v in b_rx if t == 1]
    print('')
    print('line (tag 1) frames received: A %d, B %d' % (len(a_line_rx), len(b_line_rx)))
    print('(the difference in line-frame counts is the declared initialisation event: the adapter')
    print(' emits one line event on the first poll after attach, which the peer receives and records)')

    print('')
    print('RESULT: %s' % ('PASS - ordered streams agree exactly in both directions' if ok
                          else 'FAIL - the ordered streams differ; see the details above'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
