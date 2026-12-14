"""Builds link_nav with the cartridge and the BIOS recompiled (blocks linked in). usage: python tools/build_link_nav.py ROM OUT_EXE"""
import glob, os, subprocess, sys, shutil
root = os.getcwd(); rom = os.path.abspath(sys.argv[1]); exe = os.path.abspath(sys.argv[2])
work = exe + '_gen'; shutil.rmtree(work, ignore_errors=True); os.makedirs(work)
r = subprocess.run([os.path.join(root, 'build', 'recomp.exe'), '-o', work, '-t', 'rom', '-rom', rom, '-region', '200000-1000000', '-entry'], capture_output=True, text=True)
if r.returncode: sys.exit('lift failed: ' + r.stderr[-300:])
core = ['tools/link_nav.c', 'src/hw/ngpc.c', 'src/hw/k2ge.c', 'src/hw/z80.c', 'src/hw/psg.c', 'src/rt/rt_dispatch.c', 'src/core/t900_decode.c', 'src/core/t900_disasm.c', 'src/core/t900_exec.c']
srcs = core + sorted(glob.glob(os.path.join(root, 'build', 'gen_bios', '*.c'))) + sorted(glob.glob(os.path.join(work, '*.c')))
cc = subprocess.run(['clang', '-O1', '-w', '-Isrc/core', '-Isrc/rt', '-Isrc/hw', '-Isrc/frontend'] + srcs + ['-o', exe, '-lws2_32', '-lwinmm', '-lm'], capture_output=True, text=True)
if cc.returncode: sys.exit('compile failed: ' + cc.stderr[-600:])
shutil.rmtree(work, ignore_errors=True); print(exe)
