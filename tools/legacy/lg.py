import glob,os,subprocess,re,time,sys,collections
from PIL import Image
B=glob.glob('roms/BIOS/*.ngp')[0]; X=os.path.abspath('build/link_nav.exe')
def rom(v): return [f for f in glob.glob('roms/Neo Geo Pocket Color/*.ngc') if v in f and 'Beta' not in f][0]
def mk(steps,tail_from,tail_to,tail_step=60,tail_mask=16):
    ev=['%d:%d:6'%(f,m) for f,m in steps]
    ev+=['%d:%d:6'%(f,tail_mask) for f in range(tail_from,tail_to,tail_step)]
    return ','.join(ev)
def pair(game,sa,sb,frames,port,tag,delay=0,jit=0,drop=0,snaps='',rec=False,exe=None,rt_from=2400,aend=1390):
    r=rom(game); exe=exe or X
    base=dict(os.environ,PACE='2',RT_FROM=str(rt_from),LINK_DELAY_MS=str(delay),LINK_JITTER_MS=str(jit),LINK_DROP_N=str(drop),LINK_TRACE='1')
    out={}
    procs=[]
    for role,s in (('a',sa),('b',sb)):
        env=dict(base,GAME_BTN=s)
        if role=='b' and os.environ.get('REACT_B'): env['REACT']=os.environ['REACT_B']
        if snaps: env['SNAP']='build/shots/lg/%s_%s:%s'%(tag,role,snaps)
        env['FBLOG']='build/fb_%s_%s.txt'%(tag,role)
        if rec: env['REC']='build/rec_%s_%s.txt'%(tag,role); env['DIGLOG']='build/dig_%s_%s.txt'%(tag,role)
        ef=open('build/lgerr_%s_%s.txt'%(tag,role),'w'); of=open('build/lgout_%s_%s.txt'%(tag,role),'w')
        procs.append((subprocess.Popen([exe,role,str(port),B,r,str(frames),str(aend)],env=env,stdout=of,stderr=ef),ef,of))
        time.sleep(float(os.environ.get('LG_GAP','1')))
    res=[]
    for p,ef,of in procs:
        p.wait(); ef.close(); of.close()
    for role in 'ab':
        res.append((open('build/lgout_%s_%s.txt'%(tag,role)).read(),open('build/lgerr_%s_%s.txt'%(tag,role)).read()))
    m=[re.search(r'digest (\w+) tx (\d+) rx (\d+)',o) for o,e in res]
    f8=[len(re.findall(r'^tx data F8',e,re.M)) for o,e in res]
    tx=[int(x.group(2)) if x else 0 for x in m]; dg=[x.group(1) if x else '' for x in m]
    return tx,f8,dg,res
def sheet(tag,out):
    fs=sorted(glob.glob('build/shots/lg/%s_a_*.ppm'%tag))+sorted(glob.glob('build/shots/lg/%s_b_*.ppm'%tag))
    ims=[Image.open(f).convert('RGB') for f in fs]; w,h=ims[0].size; n=len(ims)//2
    s=Image.new('RGB',(w*n,h*2))
    for i,im in enumerate(ims): s.paste(im,((i%n)*w,(i//n)*h))
    s.save(out)

def sync(tag,f0,f1,win=4):
    """fraction of A's frame digests in [f0,f1) that equal some B frame digest within +-win frames (screens agree), and distinct A screens"""
    def rd(c):
        d={}
        for l in open('build/fb_%s_%s.txt'%(tag,c)):
            a,b=l.split(); d[int(a)]=b
        return d
    a=rd('a'); b=rd('b'); n=0; ok=0; dist=set()
    for f in range(f0,min(f1,max(a))):
        n+=1; dist.add(a[f])
        if any(b.get(f+k)==a[f] for k in range(-win,win+1)): ok+=1
    return ok,n,len(dist)

def fightscripts(enter,fstart,end,tap_from=None):
    """enter: event string common to both (menu path + confirm taps); then different input scripts per console from fstart"""
    common=enter
    a=common; b=common
    for f in range(fstart,end,50):
        a+=',%d:8:20,%d:16:4'%(f,f+25); b+=',%d:4:20,%d:32:4'%(f+10,f+30)
    return a,b
GAMES={
 'lb':dict(g='Last Blade',enter='1450:16:6,1500:2:6,1540:16:6'+''.join(',%d:16:6'%f for f in range(1700,2400,80)),fs=2500,aend=1390),
 'sv':dict(g='Match of the Millennium',enter='1450:16:6,1600:8:10,1660:16:6,1760:16:6,1860:16:6'+''.join(',%d:16:6'%f for f in range(1960,2400,70)),fs=2400,aend=1390),
 'ff':dict(g='Fatal Fury',enter='1450:16:6,1560:2:20,1700:16:6'+''.join(',%d:16:6'%f for f in range(1800,2300,60)),fs=2300,aend=1390),
 'kof':dict(g='King of Fighters R-2 - Pocket Fighting Series (World) (En,Ja).ngc',enter='3300:16:6,3500:16:6,3800:2:6,3860:2:6,3930:16:6'+''.join(',%d:16:6'%f for f in range(4100,5000,100)),fs=5000,aend=1290),
}
def run(key,frames,port,tag,delay=0,jit=0,drop=0,skew=100):
    c=GAMES[key]; a,b=fightscripts(c['enter'],c['fs'],frames)
    os.environ['SKEW_MS']=str(skew)
    tx,f8,dg,res=pair(c['g'],a,b,frames,port,tag,delay,jit,drop,rt_from=0,aend=c['aend'])
    ok,n,d=sync(tag,c['fs']+200,frames-50)
    return tx,ok,n,d
