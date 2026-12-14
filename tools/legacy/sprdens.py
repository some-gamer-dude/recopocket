import subprocess,glob,os
from concurrent.futures import ThreadPoolExecutor
bios=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
def one(r):
    o=subprocess.run([os.path.abspath('build/sprdens.exe'),bios,r,'2600'],capture_output=True,text=True).stdout.split()
    return os.path.basename(r),int(o[0]),int(o[1])
res=[]
with ThreadPoolExecutor(6) as ex: res=list(ex.map(one,roms))
res.sort(key=lambda t:-t[1])
for n,m,c in res[:8]: print(m,c,n)
print('max',res[0][1],'ROMs with bit7 set:',sum(1 for r in res if r[2]),'of',len(res))
