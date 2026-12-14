import sys,os; sys.path.insert(0,'build')
import lg
lg.rom=lambda v:"roms/Neo Geo Pocket Color/Crush Roller (World) (En,Ja).ngc"
base='25,113,FFFFFF,16,20,40;34,116,FF6600,2,8,30;34,124,FF6600,2,8,30;34,132,FF6600,2,8,30;34,140,FF6600,16,8,40;20,19,FFDD00,16,8,'
da,db,tag,n=int(sys.argv[1]),int(sys.argv[2]),sys.argv[3],int(sys.argv[4])
os.environ['REACT']=base+str(da); os.environ['REACT_B']=base+str(db)
tx,f8,dg,res=lg.pair('x','9000:16:1','9000:16:1',n,int(sys.argv[5]),tag,snaps='2800,3200,3600,4200,4800,%d'%(n-10),rt_from=0,rec=os.environ.get('RECON')=='1')
print(tx,dg); lg.sheet(tag,'build/shots/lg/%s.png'%tag)
