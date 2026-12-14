import sys,os; sys.path.insert(0,'build')
import lg
w=sys.argv[1]
if w=='ff':
    lg.rom=lambda v:[f for f in __import__('glob').glob('roms/Neo Geo Pocket Color/*.ngc') if 'Fatal Fury' in f and 'Beta' not in f][0]
    tl=lambda o:''.join(',%d:16:6'%(f+o) for f in range(2100,5200,70))
    sa='1500:16:6,1560:2:20,1640:16:6'+tl(0); sb='1500:16:6,1560:2:20,1700:16:6'+tl(25)
    n=5200
else:
    lg.rom=lambda v:"roms/Neo Geo Pocket Color/SNK Gals' Fighters (USA, Europe).ngc"
    tl=lambda o:''.join(',%d:16:6'%(f+o) for f in range(2000,5200,70))
    sa='1500:16:6,1600:2:6,1700:16:6'+tl(0); sb='1500:16:6,1600:2:6,1760:16:6'+tl(30); n=5200
tx,f8,dg,res=lg.pair('x',sa,sb,n,int(sys.argv[2]),'rg'+w,snaps='3000,4000,5190',rt_from=0)
print(w,tx,dg)
