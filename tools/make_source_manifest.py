#!/usr/bin/env python3
"""Regenerate the canonical preflight source manifest.

Run from the repository root:
    python tools/make_source_manifest.py

The manifest records the CANONICAL SHA-256 (CRLF folded to LF) of every production and
test source file, so that the baseline can be re-verified on any checkout.
"""

import datetime
import hashlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'docs', 'validation', 'preflight_source_manifest.txt')


def canonical_hash(path):
    with open(path, 'rb') as f:
        raw = f.read()
    return hashlib.sha256(raw.replace(b'\r\n', b'\n')).hexdigest()


def collect(subdir):
    found = []
    for root, dirs, files in os.walk(os.path.join(ROOT, subdir)):
        dirs.sort()
        for name in sorted(files):
            full = os.path.join(root, name)
            rel = os.path.relpath(full, ROOT).replace(os.sep, '/')
            found.append(rel)
    return sorted(found)


def main():
    lines = []
    lines.append('RECOPOCKET PREFLIGHT SOURCE MANIFEST (RP-WP02 baseline)')
    lines.append('')
    lines.append('Hashes are CANONICAL: SHA-256 of the file bytes with CRLF folded to LF.')
    lines.append('The repository stores LF line endings (.gitattributes), while the original')
    lines.append('development working tree carried a mix of CRLF and LF. Canonical hashing makes')
    lines.append('the baseline verifiable on any checkout, on any platform.')
    lines.append('')
    lines.append('Verify with:  python tools/verify_sources.py')
    lines.append('')
    lines.append('generated: ' + datetime.datetime.now().astimezone().strftime('%Y-%m-%d %H:%M:%S %z'))
    lines.append('')

    total = 0
    for title, subdir in (('production source', 'src'), ('established test source', 'tests')):
        lines.append('## %s (%s/)' % (title, subdir))
        files = collect(subdir)
        for rel in files:
            lines.append('%s  %s' % (canonical_hash(os.path.join(ROOT, rel))[:16], rel))
        lines.append('')
        total += len(files)

    lines.append('Files recorded: %d' % total)
    lines.append('')
    lines.append('Truncated to 16 hex characters. The canonical hash is the SHA-256 of the')
    lines.append('file contents after folding CRLF to LF.')

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print('wrote %s (%d files)' % (os.path.relpath(OUT, ROOT), total))
    return 0


if __name__ == '__main__':
    sys.exit(main())
