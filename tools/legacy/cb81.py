import glob,os,re,subprocess,collections
SP=r"C:\Users\Carpool\AppData\Local\Temp\claude\s\076131840772\scratchpad\ngpcdis"
roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc')); gens=sorted(os.listdir('build/gen'))
from concurrent.futures import ThreadPoolExecutor
def run(i):
    rom=roms[i]; asm=os.path.join(SP,'c%03d.asm'%i)
    subprocess.run(['python','-I',os.path.join(SP,'ngpc_disasm.py'),rom,'-o',asm],capture_output=True)
    addrs=set()
    for f in glob.glob('build/gen/%s/*.c'%gens[i]):
        for m in re.finditer(r'/\* ([0-9A-F]{6}) [A-Z]',open(f,errors='ignore').read()): addrs.add(int(m.group(1),16))
    fl=[]
    for l in open(asm,encoding='utf-8'):
        m=re.match(r'0x([0-9A-F]{6}): (CB [0-9A-F]{2})\b.*!BROKEN',l)
        if m: fl.append((int(m.group(1),16),m.group(2),l.strip()))
    os.remove(asm)
    return i,fl,addrs
tot=collections.Counter(); ex=[]
with ThreadPoolExecutor(6) as e:
    for i,fl,addrs in e.map(run,range(len(roms))):
        for a,b,l in fl:
            real=a in addrs; tot[(b=='CB 81',real)]+=1
            if real and len(ex)<6: ex.append((os.path.basename(roms[i]),l[:90]))
print('flagged CB-prefix (is CB 81, reached by lifter):',dict(tot))
for x in ex: print(x)
