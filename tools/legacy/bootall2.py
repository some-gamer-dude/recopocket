import glob,os,re,subprocess,sys
BIOS=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc')); frames=sys.argv[1]
from concurrent.futures import ThreadPoolExecutor
def run(r): return r,subprocess.run([os.path.abspath('build/boot_sys.exe'),BIOS,r,frames,'1'],capture_output=True,text=True).stdout.strip()
n=0;off=[];bad=[]
with ThreadPoolExecutor(6) as e:
    for r,o in e.map(run,roms):
        m=re.search(r'handoff_frame=(-?\d+) pc=([0-9A-F]+).*wd=(\d+) undef=(\d+)',o)
        if not m or int(m.group(1))<0 or int(m.group(4)): bad.append(os.path.basename(r)); continue
        n+=1
        if int(m.group(2),16)>=0xFF0000 or int(m.group(3))>0: off.append((os.path.basename(r)[:48],'pc='+m.group(2),'wd='+m.group(3)))
print('reached cartridge:',n,'of',len(roms),'| not reached/undef:',bad)
print('ended in BIOS or watchdog expiries >0:',len(off))
for x in off: print(x)
