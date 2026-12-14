#!/usr/bin/env python3
"""Verify that the tracked source matches the recorded preflight baseline.

The repository stores text files with LF line endings (see .gitattributes), while the
original working tree on the development machine carried a mix of CRLF and LF. The
*content* is identical either way, and the compiler is insensitive to the difference.

This tool therefore compares CANONICAL hashes: the SHA-256 of the file bytes after
CRLF has been folded to LF. That value is identical for the original working-tree
file and for the same file checked out fresh on any platform, so the baseline can be
re-verified anywhere.

Usage:
  python tools/verify_sources.py                 verify against the tracked manifest
  python tools/verify_sources.py --manifest X    verify against another manifest
"""

import argparse
import hashlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_MANIFEST = os.path.join(ROOT, 'docs', 'validation', 'preflight_source_manifest.txt')


def canonical_hash(path):
    with open(path, 'rb') as f:
        raw = f.read()
    return hashlib.sha256(raw.replace(b'\r\n', b'\n')).hexdigest()


def parse(path):
    """Return [(sha256_prefix, relpath, tag), ...] from a manifest file."""
    entries = []
    section = None
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('## '):
                section = line[3:].strip()
                continue
            if not line or line.startswith('#') or line.startswith('generated:'):
                continue
            if line.startswith('production files:'):
                continue
            parts = line.split(None, 1)
            if len(parts) != 2 or len(parts[0]) < 16:
                continue
            entries.append((parts[0].lower(), parts[1].strip(), section))
    return entries


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--manifest', default=DEFAULT_MANIFEST)
    args = ap.parse_args()

    if not os.path.exists(args.manifest):
        print('manifest not found: %s' % args.manifest)
        return 2

    entries = parse(args.manifest)
    if not entries:
        print('no entries in manifest: %s' % args.manifest)
        return 2

    bad = 0
    for want, rel, section in entries:
        full = os.path.join(ROOT, rel.replace('/', os.sep))
        if not os.path.exists(full):
            print('MISSING  %s' % rel)
            bad += 1
            continue
        got = canonical_hash(full)
        if got[:len(want)] != want:
            print('CHANGED  %s  expected %s got %s' % (rel, want, got[:16]))
            bad += 1

    print('')
    print('source integrity: %d/%d files match the baseline' % (len(entries) - bad, len(entries)))
    if bad:
        print('RESULT: FAIL (%d mismatches)' % bad)
        return 1
    print('RESULT: PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
