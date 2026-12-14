import subprocess,glob,os,wave,numpy as np
from concurrent.futures import ThreadPoolExecutor
os.chdir(r'C:\Users\Carpool\Desktop\RecoPocket_Project')
bios=os.path.abspath(glob.glob('roms/BIOS/*.ngp')[0])
rom=os.path.abspath('roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc')
exe=os.path.abspath('build/sound_test.exe')
os.makedirs('build/audio/lb',exist_ok=True)
def one(c):
    out=os.path.abspath(f'build/audio/lb/cmd_{c:02X}.wav')
    subprocess.run([exe,bios,rom,'1700',str(c),'40',out])
    w=wave.open(out);a=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,2)/32768.
    r=[float(np.sqrt((a[i:i+48000]**2).mean())) for i in range(0,len(a)-48000,48000)]
    return c,sum(1 for x in r if x>0.005),max(r) if r else 0,float(np.abs(a).max())
with ThreadPoolExecutor(6) as ex: res=list(ex.map(one,range(0,0x40)))
for c,act,mx,pk in res: print('cmd %02X active_s %2d maxrms %.3f peak %.2f'%(c,act,mx,pk))
print('DONE')
