import sys,os; sys.path.insert(0,'build')
os.environ.pop('SKEW_MS',None)
from lg import *
R='King of Fighters R-2 - Pocket Fighting Series (World) (En,Ja).ngc'
FR=7000
s='3300:16:6,3500:16:6,3800:2:6,3920:2:6,4040:16:6'+''.join(',%d:16:6'%f for f in range(4200,FR,100))+''.join(',%d:8:6'%f for f in range(4450,FR,450))
conds=[('d0',0,0,0),('d4',4,0,0),('d8',8,0,0),('d16',16,0,0),('d33',33,0,0),('j8',8,8,0),('x400',0,0,400)]
for name,d,j,x in conds:
    best=None
    for att in range(3):
        tx,f8,dg,res=pair(R,s,s,FR,48600+att*20+len(name),'kl_'+name,delay=d,jit=j,drop=x,snaps='%d,%d'%(FR-1500,FR-5),rt_from=1300,aend=1290)
        if min(tx)>1500 or att==2: best=(tx,dg); break
    ok,n,dd=sync('kl_'+name,5200,FR-50)
    print(name,'delay',d,'jit',j,'drop',x,'tx',best[0],'digests',best[1],'attempt',att+1,flush=True)
print('DONE',flush=True)
