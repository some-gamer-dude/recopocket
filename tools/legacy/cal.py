import sys; sys.path.insert(0,'build')
from lg import *
def cal(key,game,script,f0=1500,f1=2700,step=75,cols=8):
    snaps=','.join(str(f) for f in range(f0,f1,step))
    env=dict(os.environ,GAME_BTN=script,SNAP='build/shots/lg/cal_%s:%s'%(key,snaps))
    subprocess.run([X,'n','0',B,rom(game),str(f1+10),'1390'],env=env,capture_output=True)
    fs=sorted(glob.glob('build/shots/lg/cal_%s_*.ppm'%key)); ims=[Image.open(f).convert('RGB').resize((120,114)) for f in fs]
    rows=(len(ims)+cols-1)//cols; s=Image.new('RGB',(120*cols,114*rows))
    for i,im in enumerate(ims): s.paste(im,((i%cols)*120,(i//cols)*114))
    s.save('build/shots/lg/cal_%s.png'%key)
if __name__=='__main__':
    cal('ff','Fatal Fury','1450:16:6,1700:2:6,1760:16:6')
    cal('ten','Pocket Tennis','1450:16:6,1700:2:6,1760:16:6')
    cal('gal',"Gals' Fighters (USA",'1450:16:6,1700:2:6,1760:16:6')
    cal('svc','Match of the Millennium','1450:16:6,1800:16:6,2000:8:6,2060:16:6')
