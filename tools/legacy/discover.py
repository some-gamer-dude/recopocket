import glob,os,subprocess,sys,re,collections
from concurrent.futures import ThreadPoolExecutor
root=os.getcwd(); bios=glob.glob('roms/BIOS/*.ngp')[0]
roms=[f for f in sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc')) if re.search(r'Match of the Millennium|Fatal Fury|Samurai Shodown|Gals. Fighters \(USA|Pocket Tennis|Clash - SNK',os.path.basename(f)) and not re.search(r'Beta',f)]
def script(i):
    b=['1450:16:6']
    b.append('1800:16:6')
    t=1900
    for k in range(i): b.append('%d:2:6'%t); t+=25
    t+=30
    while t<4400: b.append('%d:16:6'%t); t+=60
    return ','.join(b)
def run(job):
    n,i=job; rom=roms[n]; port=47000+n*10+i
    env=dict(os.environ,PACE='1',GAME_BTN=script(i),SNAP='build/shots/d%d_%d:2500,4400'%(n,i))
    pa=subprocess.Popen([os.path.abspath('build/link_nav.exe'),'a',str(port),bios,rom,'4500','1390'],env=env,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
    import time; time.sleep(0.7)
    pb=subprocess.run([os.path.abspath('build/link_nav.exe'),'b',str(port),bios,rom,'4500','1390'],env=env,capture_output=True,text=True)
    oa=pa.communicate()[0]
    m=re.search(r'tx (\d+) rx (\d+)',oa); return n,i,(int(m.group(1)),int(m.group(2))) if m else (0,0)
print([os.path.basename(r)[:40] for r in roms]);jobs=[(n,i) for n in range(len(roms)) for i in range(5)]
res=collections.defaultdict(dict)
with ThreadPoolExecutor(4) as ex:
    for n,i,t in ex.map(run,jobs):
        res[n][i]=t
        if i==4: print('%-75s %s'%(os.path.basename(roms[n])[:75],' '.join('%d:%d/%d'%(k,v[0],v[1]) for k,v in sorted(res[n].items()))),flush=True)
print('DONE')
