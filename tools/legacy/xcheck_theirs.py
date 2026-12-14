import re,sys,subprocess,glob,os
asm,img,base,gens=sys.argv[1],sys.argv[2],sys.argv[3],sys.argv[4:]
addrs=set()
for g in gens:
    for f in glob.glob(g):
        for m in re.finditer(r'/\* ([0-9A-F]{6}) [A-Z]',open(f,errors='ignore').read()): addrs.add(int(m.group(1),16))
addrs=sorted(addrs)
theirs={}
for l in open(asm,encoding='utf-8'):
    m=re.match(r'0x([0-9A-F]{6}): ((?:[0-9A-F]{2} ?)+)\s+(\S+)(.*)',l)
    if m: theirs[int(m.group(1),16)]=(len(m.group(2).split()),m.group(3),m.group(4).strip())
mine=subprocess.run([os.path.abspath('build/declen.exe'),img,base],input='\n'.join('%X'%a for a in addrs),capture_output=True,text=True).stdout.splitlines()
mm={}
for l in mine:
    p=l.split(None,2); mm[int(p[0],16)]=(int(p[1]),p[2])
both=same=0; diffs=[]; nothere=0; undef=0
for a in addrs:
    if a not in theirs: nothere+=1; continue
    both+=1
    t=theirs[a]; m=mm[a]
    if t[1]=='db': undef+=1; diffs.append((a,'THEIRS db',m)); continue
    if t[0]==m[0]: same+=1
    else: diffs.append((a,'LEN theirs=%d %s %s'%(t[0],t[1],t[2][:40]),m))
print('my verified instructions:',len(addrs),'| present as instruction starts in their sweep:',both,'| same length:',same,'| their db:',undef,'| length differs:',len(diffs)-undef,'| not an instruction start in their sweep:',nothere)
for d in diffs[:int(os.environ.get('N','25'))]: print('%06X  %s  | mine: len %d %s'%(d[0],d[1],d[2][0],d[2][1]))
