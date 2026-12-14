"""Generates the RP-WP02 candidate manifest: baseline hashes vs the current working tree.

Usage: python build/scratch/wp02/make_manifest.py BASE_MANIFEST OUT_MANIFEST

The baseline manifest is the G0 preparation manifest (build/scratch/g0/baseline_manifest.txt).
Files that the baseline recorded by bare name (the generated BIOS sources) are resolved against
build/gen_bios/ so that a missing file is reported rather than silently compared against nothing.
"""
import hashlib
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))


def sha16(path):
    try:
        with open(path, 'rb') as f:
            return hashlib.sha256(f.read()).hexdigest()[:16].upper()
    except OSError:
        return None


def main():
    base_path, out_path = sys.argv[1], sys.argv[2]
    base = {}
    generated = []
    with open(base_path) as f:
        for line in f:
            m = re.match(r'^([0-9A-F]{16})\s+(\S+)$', line.strip())
            if not m:
                continue
            h, name = m.group(1), m.group(2)
            if '/' in name or '\\' in name:
                base[name.replace('\\', '/')] = h
            elif os.path.exists(os.path.join(ROOT, name)):
                base[name] = h          # a project file recorded by bare name
            else:
                generated.append((name, h))

    lines = []
    lines.append('RECOPOCKET RP-WP02 CANDIDATE MANIFEST (G2 transport hardening)')
    lines.append('baseline: %s' % os.path.relpath(base_path, ROOT).replace('\\', '/'))
    lines.append('generated sources: build/gen_bios/')
    lines.append('')
    lines.append('%-30s %-18s %-18s %s' % ('file', 'baseline', 'candidate', 'status'))
    modified, unchanged = [], 0
    for name in sorted(base):
        p = os.path.join(ROOT, name)
        now = sha16(p)
        if now is None:
            lines.append('%-30s %-18s %-18s %s' % (name, base[name], '(missing)', 'MISSING'))
            continue
        st = 'UNCHANGED' if now == base[name] else 'MODIFIED'
        if st == 'MODIFIED':
            modified.append(name)
        else:
            unchanged += 1
        lines.append('%-30s %-18s %-18s %s' % (name, base[name], now, st))

    lines.append('')
    lines.append('## modified files')
    for m in modified:
        lines.append('  %s' % m)
    lines.append('')
    lines.append('## generated sources')
    for name, h in sorted(generated):
        now = sha16(os.path.join(ROOT, 'build', 'gen_bios', name))
        lines.append('  build/gen_bios/%s  baseline %s  candidate %s  %s'
                     % (name, h, now or '(missing)', 'UNCHANGED' if now == h else 'MODIFIED'))
    lines.append('')
    lines.append('## summary: %d project files compared, %d modified, %d unchanged'
                 % (len(base), len(modified), unchanged))

    with open(out_path, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
