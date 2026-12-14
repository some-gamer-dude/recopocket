import glob,os,re,subprocess,sys,collections
SP=r"C:\Users\Carpool\AppData\Local\Temp\claude\s\076131840772\scratchpad\ngpcdis"
BIOS=glob.glob('roms/BIOS/*.ngp')[0]
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
frames=sys.argv[1]; only=sys.argv[2:] 
from concurrent.futures import ThreadPoolExecutor
def run(i):
    rom=roms[i]; asm=os.path.join(SP,'h%03d.asm'%i); lst=os.path.join(SP,'h%03d.txt'%i)
    subprocess.run(['python','-I',os.path.join(SP,'ngpc_disasm.py'),rom,'-o',asm],capture_output=True)
    n=0
    with open(lst,'w') as o:
        for l in open(asm,encoding='utf-8'):
            m=re.match(r'0x([0-9A-F]{6}): CB 81\b',l)
            if m: o.write(m.group(1)+'\n'); n+=1
    os.remove(asm)
    out=subprocess.run([os.path.abspath('build/hit_sys.exe'),BIOS,rom,frames,lst],capture_output=True,text=True).stdout.strip()
    return i,n,out
idx=[i for i in range(len(roms)) if not only or any(o.lower() in roms[i].lower() for o in only)]
tot=collections.Counter(); roms_hit=0
with ThreadPoolExecutor(6) as e:
    for i,n,out in e.map(run,idx):
        m=re.search(r'executed_addrs=(\d+) executions=(\d+) frames=(\d+)',out)
        if not m: print('ERR',roms[i],out); continue
        a,x,f=map(int,m.groups()); tot['flagged']+=n; tot['exec_addrs']+=a; tot['executions']+=x; roms_hit+=a>0
        if a: print(os.path.basename(roms[i])[:50],'flagged',n,'executed addrs',a,'executions',x,'frames',f,flush=True)
print(dict(tot),'ROMs executing >=1 CB 81:',roms_hit,'of',len(idx))
