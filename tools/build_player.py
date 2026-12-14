"""Builds a player executable with the cartridge and the BIOS recompiled to C.
Usage: python tools/build_player.py ROM [OUT_DIR]      -> OUT_DIR/<rom name>.exe (default build/player)
Set CONSOLE=1 for a console-subsystem build (smoke tests print to the terminal).
The executable takes: BIOS ROM [--scale N] [--frames N] [--interp]
"""
import glob, os, re, subprocess, sys, shutil
root = os.getcwd()
rom = os.path.abspath(sys.argv[1]); out = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.join('build', 'player'))
name = re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(rom)[:-4]).strip('_')
work = os.path.join(out, name + '_gen'); shutil.rmtree(work, ignore_errors=True); os.makedirs(work)
r = subprocess.run([os.path.join(root, 'build', 'recomp.exe'), '-o', work, '-t', 'rom', '-rom', rom, '-region', '200000-1000000', '-entry'], capture_output=True, text=True)
if r.returncode: sys.exit('lift failed: ' + r.stderr[-300:])
print(r.stdout.strip().splitlines()[-1])
core = ['src/frontend/win32_main.c', 'src/frontend/host_config.c', 'src/frontend/host_input.c',
        'src/frontend/host_menu.c', 'src/frontend/host_save.c',
        'src/hw/ngpc.c', 'src/hw/k2ge.c', 'src/hw/z80.c', 'src/hw/psg.c',
        'src/rt/rt_dispatch.c', 'src/core/t900_decode.c', 'src/core/t900_disasm.c', 'src/core/t900_exec.c']
srcs = core + sorted(glob.glob(os.path.join(root, 'build', 'gen_bios', '*.c'))) + sorted(glob.glob(os.path.join(work, '*.c')))
exe = os.path.join(out, name + '.exe')
# xinput/dinput8/ole32 back the controller layer; bcrypt backs the save header hash.
libs = ['-lgdi32', '-luser32', '-lwinmm', '-lws2_32', '-lxinput', '-ldinput8', '-lole32', '-lbcrypt', '-lm']
flags = ['-O1', '-w', '-Isrc/core', '-Isrc/rt', '-Isrc/hw', '-Isrc/frontend']
cc = subprocess.run(['clang'] + flags + srcs + ['-o', exe] + libs + ([] if os.environ.get('CONSOLE') else ['-Wl,/subsystem:windows', '-Wl,/entry:mainCRTStartup']), capture_output=True, text=True, cwd=root)
if cc.returncode and not os.environ.get('CONSOLE'):
    cc = subprocess.run(['clang'] + flags + srcs + ['-o', exe] + libs + ['-mwindows'], capture_output=True, text=True, cwd=root)
if cc.returncode: sys.exit('compile failed: ' + cc.stderr[-600:])
shutil.rmtree(work, ignore_errors=True)
print(exe)
