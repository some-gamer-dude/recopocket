import sys,re
from PIL import Image
def strip(title_ppm, tag, frames, out, prefix=None):
    T=Image.open(title_ppm).convert('RGB'); w,h=T.size
    s=Image.new('RGB',(w*(1+len(frames)),h*2),(255,255,255)); s.paste(T,(0,0))
    for i,f in enumerate(frames):
        for j,r in enumerate('ab'): s.paste(Image.open('build/shots/lg/%s_%s_%s.ppm'%(tag,r,f)).convert('RGB'),((i+1)*w,j*h))
    s.save(out)
def add(name, key, entry, shot):
    p=open('build/mkpdf_link.py',encoding='utf-8').read()
    p=p.replace('\n]\nORDER',entry+']\nORDER',1)
    p=p.replace("SHOTS = {","SHOTS = {%r: %r, "%(key,shot),1)
    open('build/mkpdf_link.py','w',encoding='utf-8').write(p)
