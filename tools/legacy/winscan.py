import subprocess,glob,os,collections
from concurrent.futures import ThreadPoolExecutor
bios=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
def one(r):
    o=subprocess.run([os.path.abspath('build/winscan.exe'),bios,r,'2200'],capture_output=True,text=True).stdout
    return os.path.basename(r),o.split('\n')
tot=collections.Counter();per={}
with ThreadPoolExecutor(6) as ex:
    for n,l in ex.map(one,roms):
        for s in l:
            if s: tot[s]+=1; per.setdefault(s,[]).append(n)
for s,c in tot.most_common(): print(c,s, per[s][:2] if c<4 else '')
