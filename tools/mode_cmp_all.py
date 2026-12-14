"""Lifts, compiles and compares interpreter vs recompiled-block execution of the system layer for every ROM.
Usage: python tools/mode_cmp_all.py [FRAMES] [JOBS]"""
import os, subprocess, sys, shutil, glob
from concurrent.futures import ThreadPoolExecutor
root = os.getcwd()
frames = sys.argv[1] if len(sys.argv) > 1 else '2000'
jobs = int(sys.argv[2]) if len(sys.argv) > 2 else 6
bios = glob.glob(os.path.join(root, 'roms', 'BIOS', '*.ngp'))[0]
roms = sorted(glob.glob(os.path.join(root, 'roms', 'Neo Geo Pocket Color', '*.ngc')))
core = ['src/hw/ngpc.c', 'src/hw/k2ge.c', 'src/hw/z80.c', 'src/hw/psg.c', 'src/rt/rt_dispatch.c', 'src/core/t900_decode.c', 'src/core/t900_disasm.c', 'src/core/t900_exec.c', 'tools/mode_cmp.c']
bios_gen = sorted(glob.glob(os.path.join(root, 'build', 'gen_bios', '*.c')))
work = os.path.join(root, 'build', 'mc')
shutil.rmtree(work, ignore_errors=True); os.makedirs(work)

def one(i):
    rom = roms[i]; d = os.path.join(work, '%03d' % i); os.makedirs(d)
    r = subprocess.run([os.path.join(root, 'build', 'recomp.exe'), '-o', d, '-t', 'rom', '-rom', rom, '-region', '200000-1000000', '-entry'], capture_output=True, text=True)
    if r.returncode: return i, 'LIFT FAIL ' + r.stderr[-200:]
    exe = os.path.join(d, 'mc.exe')
    cc = subprocess.run(['clang', '-O1', '-w', '-Isrc/core', '-Isrc/rt', '-Isrc/hw'] + core + bios_gen + sorted(glob.glob(os.path.join(d, '*.c'))) + ['-o', exe], capture_output=True, text=True, cwd=root)
    if cc.returncode: return i, 'COMPILE FAIL ' + cc.stderr[-300:]
    run = subprocess.run([exe, bios, rom, frames], capture_output=True, text=True)
    out = (run.stdout.strip().splitlines() or ['no output'])
    shutil.rmtree(d, ignore_errors=True)
    return i, ('OK   ' if run.returncode == 0 else 'DIFF ') + ' | '.join(out)

res = []
with ThreadPoolExecutor(jobs) as ex:
    for i, msg in ex.map(one, range(len(roms))):
        line = '%s :: %s' % (os.path.basename(roms[i]), msg); print(line, flush=True); res.append(msg)
ok = sum(1 for m in res if m.startswith('OK')); print('SUMMARY %d/%d identical' % (ok, len(res)))
