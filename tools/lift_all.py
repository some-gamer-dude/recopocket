"""Lift every ROM (entry point + BIOS-independent), optionally compile; prints per-ROM statistics."""
import glob, os, re, subprocess, sys, concurrent.futures as cf
root = os.getcwd(); exe = r'build\recomp.exe'
roms = sorted(glob.glob(os.path.join('roms', 'Neo Geo Pocket Color', '*.ngc')))
compile_ = '--compile' in sys.argv
def one(p):
    name = '%03d_' % roms.index(p) + re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(p)[:-4]).strip('_')[:40]
    d = os.path.join('build', 'gen', name); os.makedirs(d, exist_ok=True)
    for f in glob.glob(os.path.join(d, '*')):
        if os.path.isfile(f): os.remove(f)
    r = subprocess.run([exe, '-o', d, '-t', 'rom', '-rom', p, '-region', '200000-1000000', '-entry'], capture_output=True, text=True)
    m = re.search(r'(\d+) blocks, (\d+) instructions \((\d+) native, (\d+) via interpreter helper\), (\d+) undefined', r.stdout)
    st = tuple(map(int, m.groups())) if m else None
    cerr = 0
    if compile_ and st:
        os.makedirs(os.path.join(d, 'obj'), exist_ok=True)
        for c in sorted(glob.glob(os.path.join(d, 'rom_*.c'))):
            o = os.path.join(d, 'obj', os.path.basename(c)[:-2] + '.o')
            q = subprocess.run(['clang', '-O1', '-c', '-Isrc/core', '-Isrc/rt', c, '-o', o], capture_output=True, text=True)
            if q.returncode: cerr += 1; print(name, q.stderr[:300])
    return name, st, cerr, r.stderr.count('undefined at')
tot = [0]*5; cerrs = 0; undef_roms = []
with cf.ThreadPoolExecutor(8) as ex:
    for name, st, cerr, ue in ex.map(one, roms):
        if not st: print('FAILED', name); continue
        for i in range(5): tot[i] += st[i]
        cerrs += cerr
        if st[4]: undef_roms.append((name, st[4]))
print('roms', len(roms), 'blocks %d insns %d native %d helper %d undefined %d' % tuple(tot), 'compile_errors', cerrs)
print('roms with undefined:', undef_roms)
