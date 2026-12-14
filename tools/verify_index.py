#!/usr/bin/env python3
"""Verify that the Git index (what would be committed) matches the canonical manifest.

This complements tools/verify_sources.py, which checks the working tree. This one
checks the staged content, so a baseline can be validated before committing.

Usage:
    python tools/verify_index.py
"""

import hashlib
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = os.path.join(ROOT, 'docs', 'validation', 'preflight_source_manifest.txt')


def canonical(data):
    return hashlib.sha256(data.replace(b'\r\n', b'\n')).hexdigest()


def main():
    entries = []
    with open(MANIFEST, encoding='utf-8') as f:
        for line in f:
            if len(line) > 18 and line[:16].isalnum() and line[16:18] == '  ':
                h, p = line.split(None, 1)
                entries.append((h.lower(), p.strip()))

    bad = 0
    for want, rel in entries:
        path = rel.replace(os.sep, '/')
        r = subprocess.run(['git', 'show', ':' + path], cwd=ROOT, capture_output=True)
        if r.returncode != 0:
            print('NOT STAGED  %s' % rel)
            bad += 1
            continue
        got = canonical(r.stdout)[:16]
        if got != want:
            print('MISMATCH    %s  expected %s got %s' % (rel, want, got))
            bad += 1

    print('')
    print('index integrity: %d/%d staged files match the canonical baseline'
          % (len(entries) - bad, len(entries)))
    if bad:
        print('RESULT: FAIL (%d mismatches)' % bad)
        return 1
    print('RESULT: PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
