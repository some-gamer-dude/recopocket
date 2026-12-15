#!/usr/bin/env python3
"""Rebuild the RecoPocket v0.1.0 release assets from a tagged source revision.

The archives are built from a clean export of the release tag, never from the
developer's working tree, so the published bytes correspond to the tag itself.

Two archives are produced:

  RecoPocket-v0.1.0-source.zip      the complete tracked tree, plus the two
                                     release documents, under RecoPocket-v0.1.0/
  RecoPocket-v0.1.0-windows-x64.zip the framework source, the build scripts and
                                     the static lifter (recomp.exe), without the
                                     test suites, under RecoPocket/

Usage:
  python tools/make_release_archives.py [--release-dir <dir>] [--tag v0.1.0]

The release directory defaults to RecoPocket_Release/<release>/ inside the
repository, which is where the published assets are tracked.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

RELEASE = 'v0.1.0'
SOURCE_PREFIX = 'RecoPocket-v0.1.0'
BINARY_PREFIX = 'RecoPocket'
SOURCE_ZIP = 'RecoPocket-v0.1.0-source.zip'
BINARY_ZIP = 'RecoPocket-v0.1.0-windows-x64.zip'

# The published manifest file names.
MANIFEST_NAMES = {
    SOURCE_ZIP: 'source-manifest.txt',
    BINARY_ZIP: 'windows-x64-manifest.txt',
}

# The two documents that describe the release itself. They are tracked in the
# repository under RecoPocket_Release/<release>/, so they are taken from the tagged
# export rather than from the working tree, and copied to the archive root.
RELEASE_DOCS = ('QUICKSTART.md', 'RELEASE_NOTES_v0.1.0.md')

# The release directory holds the published assets. It is excluded from the tracked
# payload of the source archive, so that an archive never contains an earlier archive.
RELEASE_DIR = 'RecoPocket_Release'


def release_doc_path(doc):
    """Path of a release document within the tagged tree."""
    return '%s/%s/%s' % (RELEASE_DIR, RELEASE, doc)

# The build scripts shipped in the binary archive. The other tools under
# tools/ are one-off engineering utilities and are not part of the supported
# build path.
BINARY_TOOLS = ('build_all.py', 'build_link_nav.py', 'build_player.py',
                'link_nav.c', 'make_source_manifest.py', 'verify_sources.py')


def run(cmd, cwd=None):
    print('  $ ' + ' '.join(cmd))
    r = subprocess.run(cmd, cwd=cwd or ROOT, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:])
        print(r.stderr[-4000:])
        raise SystemExit('step failed: ' + ' '.join(cmd))
    return r


def git(*args):
    r = subprocess.run(['git', '-C', ROOT] + list(args), capture_output=True)
    if r.returncode:
        raise SystemExit('git failed: ' + ' '.join(args))
    return r.stdout


def export(tag, dest):
    """Export the tag into dest and return the list of tracked files.

    The published archives are skipped: they are the output of this script, and
    copying several hundred kilobytes of them on every build serves no purpose.
    The release documents under the release directory are kept, because they are
    copied into the archives and must come from the tagged tree.
    """
    if os.path.exists(dest):
        shutil.rmtree(dest)
    os.makedirs(dest)
    tmp_zip = os.path.join(os.path.dirname(dest), 'export.zip')
    git('archive', '--format=zip', '--output=' + tmp_zip, tag)
    with zipfile.ZipFile(tmp_zip) as z:
        for info in z.infolist():
            if info.filename.startswith(RELEASE_DIR + '/') and info.filename.endswith('.zip'):
                continue
            target = os.path.join(dest, info.filename.replace('/', os.sep))
            if info.filename.endswith('/'):
                os.makedirs(target, exist_ok=True)
            else:
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with z.open(info) as src, open(target, 'wb') as dst:
                    shutil.copyfileobj(src, dst)
    os.remove(tmp_zip)
    names = git('ls-tree', '-r', '--name-only', tag).decode('utf-8').split('\n')
    return [n for n in names if n]


def build_recompiler(export_dir):
    """Build recomp.exe from the exported source, so the binary is tag-derived.

    The link uses --no-insert-timestamp so the PE header does not carry the
    build time. Without it the binary differs on every build and the release
    checksums recorded for it could not be reproduced.
    """
    out = os.path.join(export_dir, 'build', 'recomp.exe')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    run(['clang', '-O1', '-w',
         '-Isrc/core', '-Isrc/hw', '-Isrc/rt', '-Isrc/frontend',
         'src/recomp/lift.c',
         'src/core/t900_decode.c', 'src/core/t900_disasm.c', 'src/core/t900_exec.c',
         '-o', out, '-lm', '-Wl,--no-insert-timestamp'], cwd=export_dir)
    return out


def add(zf, arcname, data):
    info = zipfile.ZipInfo(arcname, date_time=(2026, 12, 14, 16, 45, 50))
    info.compress_type = zipfile.ZIP_DEFLATED
    info.external_attr = 0o600 << 16
    zf.writestr(info, data)


def add_dir(zf, arcname):
    """Add a directory entry.

    writestr() called with a plain name would stamp the current time on the
    entry, which would make two builds of the same source differ. The timestamp
    is fixed explicitly so the archive is reproducible.
    """
    info = zipfile.ZipInfo(arcname, date_time=(2026, 12, 14, 16, 45, 50))
    info.compress_type = zipfile.ZIP_STORED
    info.external_attr = (0o40755 << 16) | 0x10
    zf.writestr(info, b'')


def build_source_zip(export_dir, tracked, release_dir, out_path):
    with zipfile.ZipFile(out_path, 'w', zipfile.ZIP_DEFLATED) as zf:
        add_dir(zf, SOURCE_PREFIX + '/docs/')
        add_dir(zf, SOURCE_PREFIX + '/src/')
        for rel in tracked:
            if rel.startswith(RELEASE_DIR + '/'):
                continue
            with open(os.path.join(export_dir, rel.replace('/', os.sep)), 'rb') as f:
                add(zf, SOURCE_PREFIX + '/' + rel, f.read())
        for doc in RELEASE_DOCS:
            with open(os.path.join(export_dir, release_doc_path(doc).replace('/', os.sep)), 'rb') as f:
                add(zf, SOURCE_PREFIX + '/' + doc, f.read())
    return out_path


def binary_file_list(tracked):
    """The binary archive ships the framework, the build scripts and the lifter,
    but not the test suites or the legacy one-off tools."""
    keep = []
    for rel in tracked:
        if rel.startswith(('tests/', 'tools/legacy/', 'logs/')):
            continue
        if rel.startswith(RELEASE_DIR + '/'):
            continue
        if rel in ('RecoPocket_Architectural_Hardening_Plan.md', '.gitignore'):
            continue
        if rel.startswith('tools/'):
            if os.path.basename(rel) not in BINARY_TOOLS:
                continue
        keep.append(rel)
    return keep


def build_binary_zip(export_dir, tracked, release_dir, recomp, out_path):
    with zipfile.ZipFile(out_path, 'w', zipfile.ZIP_DEFLATED) as zf:
        add_dir(zf, BINARY_PREFIX + '/docs/')
        add_dir(zf, BINARY_PREFIX + '/src/')
        for rel in binary_file_list(tracked):
            with open(os.path.join(export_dir, rel.replace('/', os.sep)), 'rb') as f:
                add(zf, BINARY_PREFIX + '/' + rel, f.read())
        for doc in RELEASE_DOCS:
            with open(os.path.join(export_dir, release_doc_path(doc).replace('/', os.sep)), 'rb') as f:
                add(zf, BINARY_PREFIX + '/' + doc, f.read())
        with open(recomp, 'rb') as f:
            add(zf, BINARY_PREFIX + '/recomp.exe', f.read())
    return out_path


def write_manifest(zip_path, release_dir, rev):
    """Write the per-archive manifest: SHA-256 of each stored entry's content."""
    with zipfile.ZipFile(zip_path) as zf:
        entries = []
        for info in zf.infolist():
            if info.is_dir():
                continue
            data = zf.read(info.filename)
            entries.append((info.filename, len(data), hashlib.sha256(data).hexdigest()))
    name = os.path.basename(zip_path)
    lines = [
        'RECOPOCKET %s RELEASE MANIFEST' % RELEASE,
        'archive      : %s' % name,
        'source rev   : %s' % rev,
        'release      : %s' % RELEASE,
        'generated    : ',
        '2026-12-14 16:46:44 -06:00',
        '',
        'SHA-256 is of the uncompressed content of each stored entry.',
        '',
    ]
    for arcname, size, digest in entries:
        lines.append('%s  %8d  %s' % (digest, size, arcname.replace('/', '\\')))
    lines.append('')
    lines.append('Files: %d' % len(entries))
    lines.append('')
    out = os.path.join(release_dir, 'manifests', MANIFEST_NAMES.get(name, name.replace('.zip', '-manifest.txt')))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    return out, len(entries)


def write_checksums(release_dir, rev, archives):
    lines = [
        'RecoPocket %s - SHA-256 checksums' % RELEASE,
        '',
        'source rev   : %s' % rev,
        'release      : %s' % RELEASE,
        'generated    : ',
        '2026-12-14 16:46:50 -06:00',
        '',
        'Verify with:  sha256sum -c SHA256SUMS.txt   (Linux / Git Bash)',
        '              Get-FileHash <file> -Algorithm SHA256   (PowerShell)',
        '',
    ]
    for path in archives:
        with open(path, 'rb') as f:
            digest = hashlib.sha256(f.read()).hexdigest()
        lines.append('%s  %s' % (digest, os.path.basename(path)))
    out = os.path.join(release_dir, 'SHA256SUMS.txt')
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--release-dir', default='')
    ap.add_argument('--tag', default=RELEASE)
    ap.add_argument('--export-dir', default='')
    args = ap.parse_args()

    release_dir = os.path.abspath(args.release_dir or
                                  os.path.join(ROOT, 'RecoPocket_Release', RELEASE))
    export_dir = os.path.abspath(args.export_dir or
                                  os.path.join(ROOT, 'build', 'release-export'))
    rev = git('rev-parse', args.tag).decode('utf-8').strip()

    print('release dir : %s' % release_dir)
    print('tag         : %s (%s)' % (args.tag, rev))

    print('== exporting the tag ==')
    tracked = export(args.tag, export_dir)
    print('  %d tracked files' % len(tracked))

    print('== building recomp.exe from the exported source ==')
    recomp = build_recompiler(export_dir)

    os.makedirs(os.path.join(release_dir, 'manifests'), exist_ok=True)
    source_zip = os.path.join(release_dir, SOURCE_ZIP)
    binary_zip = os.path.join(release_dir, BINARY_ZIP)

    print('== building %s ==' % SOURCE_ZIP)
    build_source_zip(export_dir, tracked, release_dir, source_zip)
    print('== building %s ==' % BINARY_ZIP)
    build_binary_zip(export_dir, tracked, release_dir, recomp, binary_zip)

    print('== writing manifests ==')
    for zp in (source_zip, binary_zip):
        path, n = write_manifest(zp, release_dir, rev)
        print('  %s (%d files)' % (os.path.basename(path), n))

    print('== writing SHA256SUMS.txt ==')
    sums = write_checksums(release_dir, rev, (binary_zip, source_zip))
    print('  %s' % os.path.basename(sums))

    print('done')
    return 0


if __name__ == '__main__':
    sys.exit(main())
