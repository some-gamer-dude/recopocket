"""RecoPocket build helper: reproduces every build artefact from tracked source.

Usage:
  python tools/build_all.py recompiler        build build/recomp.exe
  python tools/build_all.py bios               regenerate the BIOS native blocks into build/gen_bios
  python tools/build_all.py cart <pattern>    regenerate a cartridge's native blocks into build/gen
  python tools/build_all.py player <pattern> [out]  build a standalone native player
  python tools/build_all.py tests              build the unit-test binaries into build/tests
  python tools/build_all.py transport          build the link-transport fixtures into build/transport

All outputs are written under build/ and are NOT tracked by Git (see .gitignore).
The only inputs this script needs that are not in the repository are the user's own
BIOS and cartridge images, which are supplied by path.

The compiler used here is clang with the GNU MinGW driver for Windows, matching the
environment the project was developed in.  MSVC is NOT supported: the sources use
GCC/Clang extensions (e.g. __attribute__((weak))) that the MSVC C compiler rejects.
"""

import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

CORE = ['src/core/t900_decode.c', 'src/core/t900_disasm.c', 'src/core/t900_exec.c']
HW = ['src/hw/ngpc.c', 'src/hw/psg.c', 'src/hw/k2ge.c', 'src/hw/z80.c', 'src/rt/rt_dispatch.c']
INCLUDES = ['-Isrc/core', '-Isrc/hw', '-Isrc/rt', '-Isrc/frontend']
BASE = ['clang', '-O1', '-w'] + INCLUDES
LIBS = ['-lm']
WIN_LIBS = ['-lgdi32', '-luser32', '-lwinmm', '-lws2_32']

BIOS = glob.glob(os.path.join(ROOT, 'roms', 'BIOS', '*.ngp'))
CARTS = sorted(glob.glob(os.path.join(ROOT, 'roms', 'Neo Geo Pocket Color', '*.ngc')))


def run(cmd, cwd=ROOT):
    print('  $ ' + ' '.join(cmd))
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-2000:])
        print(r.stderr[-4000:])
        raise SystemExit('build step failed: ' + ' '.join(cmd))
    return r


def need_bios():
    if not BIOS:
        raise SystemExit('No BIOS image found under roms/BIOS/. Supply your own BIOS image there.')
    return BIOS[0]


def need_cart(pattern):
    hits = [c for c in CARTS if pattern.lower() in os.path.basename(c).lower()]
    if not hits:
        raise SystemExit('No cartridge matching %r under roms/Neo Geo Pocket Color/.' % pattern)
    return hits[0]


def build_recompiler():
    out = os.path.join(ROOT, 'build', 'recomp.exe')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    run(BASE + ['src/recomp/lift.c'] + CORE + ['-o', out] + LIBS)
    print('  -> ' + os.path.relpath(out, ROOT))


def build_bios():
    out = os.path.join(ROOT, 'build', 'gen_bios')
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.c')):
        os.remove(f)
    run([os.path.join(ROOT, 'build', 'recomp.exe'), '-o', out, '-t', 'bios',
         '-bios', need_bios(), '-region', 'FF0000-1000000', '-vectors'])
    print('  -> %s (%d files)' % (os.path.relpath(out, ROOT), len(glob.glob(os.path.join(out, '*.c')))))


def build_cart(rom, outdir):
    os.makedirs(outdir, exist_ok=True)
    for f in glob.glob(os.path.join(outdir, '*.c')):
        os.remove(f)
    run([os.path.join(ROOT, 'build', 'recomp.exe'), '-o', outdir, '-t', 'rom',
         '-rom', rom, '-region', '200000-1000000', '-entry'])
    return sorted(glob.glob(os.path.join(outdir, '*.c')))


def build_player(rom, outdir):
    outdir = os.path.join(ROOT, outdir)
    os.makedirs(outdir, exist_ok=True)
    work = os.path.join(outdir, '_gen')
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    srcs = build_cart(rom, work)
    # The BIOS must be recompiled to native code as well. Without these blocks the BIOS
    # runs entirely through the interpreter helper, so the player is not a static
    # recompilation of the BIOS and reports "blocks off (0 block executions)".
    bios_srcs = sorted(glob.glob(os.path.join(ROOT, 'build', 'gen_bios', '*.c')))
    if not bios_srcs:
        raise SystemExit('No generated BIOS blocks found under build/gen_bios/. '
                         'Run "python tools/build_all.py bios" first.')
    exe = os.path.join(outdir, os.path.splitext(os.path.basename(rom))[0].replace(' ', '_') + '.exe')
    frontend = ['src/frontend/win32_main.c', 'src/frontend/host_config.c',
                'src/frontend/host_input.c', 'src/frontend/host_menu.c',
                'src/frontend/host_save.c']
    libs = WIN_LIBS + ['-lxinput', '-ldinput8', '-lole32', '-lbcrypt'] + LIBS
    run(BASE + frontend + HW + CORE + bios_srcs + srcs + ['-o', exe] + libs + ['-mwindows'])
    shutil.rmtree(work, ignore_errors=True)
    print('  -> ' + os.path.relpath(exe, ROOT))


def build_tests():
    out = os.path.join(ROOT, 'build', 'tests')
    os.makedirs(out, exist_ok=True)
    # z80_test supplies its own bus stubs, so it must not also link src/hw/z80.c.
    plan = [
        ('kat', ['tests/kat.c'] + CORE, LIBS),
        ('cyc', ['tests/cyc.c'] + CORE, LIBS),
        ('exec2', ['tests/exec2.c'] + CORE, LIBS),
        ('dref', ['tests/dref.c'] + CORE, LIBS),
        ('alu_xcheck', ['tests/alu_xcheck.c'] + CORE + HW, LIBS),
        ('alu_xcheck2', ['tests/alu_xcheck2.c'] + CORE + HW, LIBS),
        ('hw_test', ['tests/hw_test.c'] + CORE + HW, LIBS),
        ('k2ge_test', ['tests/k2ge_test.c'] + CORE + HW, LIBS),
        ('z80_test', ['tests/z80_test.c', 'src/hw/z80.c'], LIBS),
        ('psg_test', ['tests/psg_test.c', 'src/hw/psg.c'], LIBS),
        # Audio pacing invariant: the host must pace the guest at the guest's own frame
        # rate so that audio production exactly matches audio consumption.
        ('audio_pacing_test', ['tests/host/audio_pacing_test.c'], LIBS),
        # Host-side player hardening fixture: configuration, save persistence and
        # the input mapping layer. Needs the Windows input and crypto libraries.
        ('host_tests', ['tests/host/host_tests.c', 'src/frontend/host_config.c',
                        'src/frontend/host_input.c', 'src/frontend/host_save.c'],
         LIBS + ['-lxinput', '-ldinput8', '-lole32', '-lbcrypt', '-luser32']),
        # Diagnostic probe: reports what the player's own input layer sees, so a
        # controller can be checked without judging it from gameplay.
        ('xinput_probe', ['tests/host/xinput_probe.c', 'src/frontend/host_input.c',
                          'src/frontend/host_config.c'],
         LIBS + ['-lxinput', '-ldinput8', '-lole32', '-luser32']),
    ]
    for name, srcs, libs in plan:
        exe = os.path.join(out, name + '.exe')
        run(BASE + srcs + ['-o', exe] + libs)
        print('  -> %s' % os.path.relpath(exe, ROOT))


def build_transport():
    out = os.path.join(ROOT, 'build', 'transport')
    os.makedirs(out, exist_ok=True)
    t = os.path.join(ROOT, 'tests', 'transport')
    for name, srcs, libs in [
        ('transport_parity', [os.path.join(t, 'transport_parity.c')] + CORE + HW, LIBS + ['-lws2_32']),
        ('stream_stress', [os.path.join(t, 'stream_stress.c')] + CORE + HW, LIBS + ['-lws2_32']),
        ('stream_bidir', [os.path.join(t, 'stream_bidir.c')] + CORE + HW, LIBS + ['-lws2_32']),
    ]:
        exe = os.path.join(out, name + '.exe')
        run(BASE + srcs + ['-o', exe] + libs)
        print('  -> %s' % os.path.relpath(exe, ROOT))
    # the link harness, used for the two-console link tests
    exe = os.path.join(out, 'link_nav.exe')
    run(BASE + ['tools/link_nav.c'] + CORE + HW + ['-o', exe] + WIN_LIBS + LIBS)
    print('  -> %s' % os.path.relpath(exe, ROOT))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    what = sys.argv[1]
    print('== %s ==' % what)
    if what == 'recompiler':
        build_recompiler()
    elif what == 'bios':
        build_bios()
    elif what == 'cart':
        build_cart(need_cart(sys.argv[2]), os.path.join(ROOT, 'build', 'gen', os.path.basename(sys.argv[2])))
    elif what == 'player':
        build_player(need_cart(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else 'build/player')
    elif what == 'tests':
        build_tests()
    elif what == 'transport':
        build_transport()
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
