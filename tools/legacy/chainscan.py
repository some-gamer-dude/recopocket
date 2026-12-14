import subprocess,glob,os
from concurrent.futures import ThreadPoolExecutor
bios=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
def one(r):
    o=subprocess.run([os.path.abspath('build/oamchain2.exe'),bios,r,'3000'],capture_output=True,text=True).stdout
    return os.path.basename(r),o
with ThreadPoolExecutor(6) as ex:
    for n,o in ex.map(one,roms):
        if o.strip(): print('==',n); print(o.rstrip())
