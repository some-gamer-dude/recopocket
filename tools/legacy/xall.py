import glob,os,re,subprocess,sys,collections
SP=r"C:\Users\Carpool\AppData\Local\Temp\claude\s\076131840772\scratchpad\ngpcdis"
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
gens=sorted(os.listdir('build/gen'))
tot=collections.Counter(); broken=collections.Counter(); bro_roms=collections.defaultdict(set)
from concurrent.futures import ThreadPoolExecutor
def run(i):
    rom=roms[i]; d=os.path.join('build','gen',gens[i]); asm=os.path.join(SP,'r%03d.asm'%i)
    subprocess.run(['python','-I',os.path.join(SP,'ngpc_disasm.py'),rom,'-o',asm],capture_output=True)
    out=subprocess.run(['python','-I','build/xcheck_theirs.py',asm,rom,'200000',d+'/*.c'],capture_output=True,text=True,env=dict(os.environ,N='5')).stdout
    br=collections.Counter()
    for l in open(asm,encoding='utf-8'):
        m=re.search(r'!BROKEN (.{0,70})',l)
        if m: br[re.sub(r'0x[0-9A-F]+','N',m.group(1))[:60]]+=1
    os.remove(asm)
    return i,out,br
with ThreadPoolExecutor(6) as ex:
    for i,out,br in ex.map(run,range(len(roms))):
        m=re.search(r'verified instructions: (\d+) \| present as instruction starts in their sweep: (\d+) \| same length: (\d+) \| their db: (\d+) \| length differs: (\d+) \| not an instruction start in their sweep: (\d+)',out)
        if not m: print('NO RESULT',roms[i],out[:200]); continue
        for k,v in zip(['mine','present','same','db','differs','absent'],map(int,m.groups())): tot[k]+=v
        if int(m.group(5)) or int(m.group(4)): print(os.path.basename(roms[i]),out.strip()[:400])
        for k,v in br.items(): broken[k]+=v; bro_roms[k].add(os.path.basename(roms[i]))
print(dict(tot))
for k,v in broken.most_common(12): print(v,len(bro_roms[k]),'ROMs',k)
