import glob,os,re,subprocess,sys
BIOS=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc')); frames=sys.argv[1]
from concurrent.futures import ThreadPoolExecutor
def run(r):
    return r,subprocess.run([os.path.abspath('build/boot_sys.exe'),BIOS,r,frames,'1'],capture_output=True,text=True).stdout.strip()
ok=0;bad=[]
with ThreadPoolExecutor(6) as e:
    for r,o in e.map(run,roms):
        m=re.search(r'handoff_frame=(-?\d+).*undef=(\d+)',o)
        good=m and int(m.group(1))>=0 and int(m.group(2))==0
        ok+=bool(good)
        if not good: bad.append((os.path.basename(r),o[:200]))
print('reached cartridge, 0 undefined opcodes:',ok,'of',len(roms))
for b in bad: print(b)
