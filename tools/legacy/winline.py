import subprocess,glob,os
from concurrent.futures import ThreadPoolExecutor
bios=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
def one(r):
    o=subprocess.run([os.path.abspath('build/winline.exe'),bios,r,'2200'],capture_output=True,text=True).stdout.strip().split(' ',3)
    return os.path.basename(r),int(o[0]),int(o[1]),int(o[2]),(o[3] if len(o)>3 else '')
with ThreadPoolExecutor(6) as ex: res=list(ex.map(one,roms))
hit=[r for r in res if r[1]]
for n,c,t,m,e in sorted(hit,key=lambda r:-r[1]): print(c,'/',t,'max changes/frame',m,n,'|',e)
print('ROMs with in-frame window change:',len(hit),'of',len(res))
