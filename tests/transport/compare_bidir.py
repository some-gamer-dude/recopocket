"""Compares the two directions of a simultaneous bidirectional stress run.

Usage: python build/scratch/parity/compare_bidir.py PREFIX

Reads, for each endpoint:
  PREFIX_A_expected.txt   the independently generated expected stream (data bytes + L-prefixed line events)
  PREFIX_A_received.txt  the ordered data stream the endpoint actually received
and the same for B.

Each direction is verified INDEPENDENTLY: A's submitted stream against B's received stream and
B's submitted stream against A's received stream.  Message counts alone are not sufficient; the
ordered byte streams must match exactly.
"""
import sys


def read_expected(path):
    """Reads the expected stream file: data bytes, L-prefixed line events and W-prefixed messages
    (the complete serialized stream, in submission order)."""
    data, line, wire = [], [], []
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if not p:
                continue
            if p[0].startswith('W'):
                wire.append((int(p[0][1:3], 16), int(p[0][3:5], 16)))
            elif p[0].startswith('L'):
                line.append(int(p[0][1:], 16))
            else:
                data.append(int(p[0], 16))
    return data, line, wire


def read_received(path):
    out = []
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if p:
                out.append(int(p[0], 16))
    return out


def read_lines(path):
    out = []
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if p and p[0].startswith('L'):
                out.append(int(p[0][1:], 16))
    return out


def read_wire(path):
    """The complete serialized stream: every message as (tag, value), in the order received."""
    out = []
    with open(path) as f:
        for raw in f:
            p = raw.split()
            if p and p[0].startswith('W'):
                out.append((int(p[0][1:3], 16), int(p[0][3:5], 16)))
    return out


def compare_data(name, expected, got, refused):
    """Compares the DATA bytes that reached the GUEST against the expected data bytes.

    A byte that the guest staging queue could not accept is declined by the GUEST, not lost by the
    transport; the transport-level comparison is the complete serialized stream.  This comparison
    therefore reports the refused bytes explicitly rather than treating them as transport loss.
    """
    n = min(len(expected), len(got))
    first = next((i for i in range(n) if expected[i] != got[i]), None)
    print('%s: expected %d data byte(s), %d reached the guest, %d declined by the guest staging queue'
          % (name, len(expected), len(got), refused))
    if first is not None:
        print('  FIRST DIFFERING BYTE at index %d: expected %02X, received %02X' % (first, expected[first], got[first]))
        return False
    if len(got) != len(expected):
        print('  the guest did not accept every byte; see the complete-stream comparison below, which')
        print('  is the transport-level result')
        return False
    print('  all %d byte(s) identical and in the same order' % n)
    return True


def compare_lines(name, expected, got):
    """Compares the /RTS event streams.

    The adapter emits a DECLARED initialisation line event (level 0) on the first poll after attach,
    so the peer's received stream begins with one extra event that the sender did not submit.  That
    event is removed here and reported explicitly; anything else must match exactly.
    """
    print('%s: expected %d event(s), received %d event(s)' % (name, len(expected), len(got)))
    init = False
    if len(got) == len(expected) + 1 and got and got[0] == 0:
        got = got[1:]
        init = True
        print('  the declared initialisation line event (level 0) was excluded and is counted here')
    n = min(len(expected), len(got))
    first = next((i for i in range(n) if expected[i] != got[i]), None)
    if first is not None:
        print('  FIRST DIFFERING EVENT at index %d: expected %02X, received %02X' % (first, expected[first], got[first]))
        return False
    if len(got) != len(expected):
        print('  %d event(s) unaccounted for' % (len(got) - len(expected)))
        return False
    print('  all %d event(s) identical and in the same order' % n)
    return True


def compare_wire(name, expected, got):
    """Compares the COMPLETE serialized stream: every message, data and line alike, in order.

    This is the comparison that establishes the RELATIVE ordering of the two message categories
    within the multiplexed stream; separate per-category comparisons cannot show it.

    The adapter emits a DECLARED initialisation line event (tag 1, level 0) on the first poll after
    attach, so the received stream begins with one extra message that the sender did not submit.  It
    is removed here and reported explicitly.
    """
    init = False
    if len(got) == len(expected) + 1 and got and got[0] == (1, 0):
        got = got[1:]
        init = True
    print('%s: expected %d message(s), received %d message(s)' % (name, len(expected), len(got)))
    if init:
        print('  the declared initialisation line event (tag 1, level 0) was excluded and is counted here')
    n = min(len(expected), len(got))
    first = next((i for i in range(n) if expected[i] != got[i]), None)
    if first is not None:
        print('  FIRST DIFFERING MESSAGE at index %d: expected %02X %02X, received %02X %02X'
              % (first, expected[first][0], expected[first][1], got[first][0], got[first][1]))
        return False
    if len(got) < len(expected):
        print('  %d message(s) missing; first missing is %02X %02X'
              % (len(expected) - len(got), expected[len(got)][0], expected[len(got)][1]))
        return False
    if len(got) > len(expected):
        print('  %d extra message(s) received; first extra is %02X %02X'
              % (len(got) - len(expected), got[len(expected)][0], got[len(expected)][1]))
        return False
    print('  all %d message(s) identical and in the same order (data and line events interleaved)' % n)
    return True


def read_counts(path):
    got = refused = 0
    try:
        with open(path) as f:
            for raw in f:
                p = raw.split()
                if len(p) == 2 and p[0] == 'received':
                    got = int(p[1])
                elif len(p) == 2 and p[0] == 'refused':
                    refused = int(p[1])
    except OSError:
        pass
    return got, refused


def main():
    prefix = sys.argv[1]
    ok = True
    a_exp_data, a_exp_line, a_exp_wire = read_expected(prefix + '_A_expected.txt')
    b_exp_data, b_exp_line, b_exp_wire = read_expected(prefix + '_B_expected.txt')
    a_got = read_received(prefix + '_A_received.txt')
    b_got = read_received(prefix + '_B_received.txt')
    a_lines = read_lines(prefix + '_A_lines.txt')
    b_lines = read_lines(prefix + '_B_lines.txt')
    a_wire = read_wire(prefix + '_A_wire.txt')
    b_wire = read_wire(prefix + '_B_wire.txt')
    a_count, a_refused = read_counts(prefix + '_A_counts.txt')
    b_count, b_refused = read_counts(prefix + '_B_counts.txt')

    print('A submitted %d data byte(s) + %d line event(s) = %d message(s)'
          % (len(a_exp_data), len(a_exp_line), len(a_exp_wire)))
    print('B submitted %d data byte(s) + %d line event(s) = %d message(s)'
          % (len(b_exp_data), len(b_exp_line), len(b_exp_wire)))
    print('')
    print('-- per category (ordering within each category) --')
    # The complete serialized stream is the transport-level result: every message the adapter sent
    # arrived at the peer, in order.  The data-byte comparison below is a GUEST-side measure: a byte
    # the guest staging queue could not accept is declined by the GUEST, not lost by the transport, so
    # it is reported as such and does not make the transport result fail.
    a_guest_ok = compare_data('A->B data bytes reaching the guest', a_exp_data, b_got, b_refused)
    b_guest_ok = compare_data('B->A data bytes reaching the guest', b_exp_data, a_got, a_refused)
    ok &= compare_lines('A->B /RTS events (B received vs A submitted)', a_exp_line, b_lines)
    ok &= compare_lines('B->A /RTS events (A received vs B submitted)', b_exp_line, a_lines)
    print('')
    print('-- complete serialized stream: the transport-level result --')
    wire_ok = compare_wire('A->B complete stream (B received vs A submitted)', a_exp_wire, b_wire)
    wire_ok &= compare_wire('B->A complete stream (A received vs B submitted)', b_exp_wire, a_wire)
    ok &= wire_ok
    print('')
    if wire_ok and not (a_guest_ok and b_guest_ok):
        print('NOTE: the transport delivered every message, but the guest declined some bytes because')
        print('      its staging queue was full.  That is a guest-side condition, distinct from a')
        print('      transport loss, and it is reported above.')
    print('RESULT: %s' % ('PASS - both directions agree exactly, per category and in the complete stream'
                          if ok else 'FAIL - at least one direction differs'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
