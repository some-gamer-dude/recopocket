#!/bin/bash
# replay.sh TAG ROM FRAMES A_END EXE_INTERP EXE_RECOMP : replay both recorded consoles in both modes, compare per-frame state digests and transmitted bytes
cd /c/Users/Carpool/Desktop/RecoPocket_Project
tag=$1; R="$2"; fr=$3; ae=$4; EI=$5; ER=$6; B=$(ls roms/BIOS/*.ngp)
for c in a b; do
 INTERP=1 REPLAY=build/rec_${tag}_$c.txt REC=build/rp_${tag}_${c}_i.txt DIGLOG=build/dg_${tag}_${c}_i.txt $ER n 0 "$B" "$R" $fr $ae > /dev/null 2>&1
 REPLAY=build/rec_${tag}_$c.txt REC=build/rp_${tag}_${c}_r.txt DIGLOG=build/dg_${tag}_${c}_r.txt $ER n 0 "$B" "$R" $fr $ae > /dev/null 2>&1
done
python -X utf8 - <<PY
import re
def rd(f): return open(f).read().splitlines()
def tx(f): return [l for l in rd(f) if l[0]=='T']
for c in 'ab':
    live=rd('build/dig_${tag}_%s.txt'%c); i=rd('build/dg_${tag}_%s_i.txt'%c); r=rd('build/dg_${tag}_%s_r.txt'%c)
    n=min(len(live),len(i),len(r))
    f1=next((k for k in range(n) if live[k]!=i[k] or live[k]!=r[k]),None); f2=next((k for k in range(n) if i[k]!=r[k]),None)
    tl=tx('build/rec_${tag}_%s.txt'%c); ti=tx('build/rp_${tag}_%s_i.txt'%c); tr=tx('build/rp_${tag}_%s_r.txt'%c)
    print('${tag} console',c,'frames',n,'| live==replays:',f1 is None, ('first diff frame %s'%f1) if f1 is not None else '', '| interp==recompiled:',f2 is None, ('first diff frame %s'%f2) if f2 is not None else '', '| tx bytes live/interp/recomp',len(tl),len(ti),len(tr),'| tx lines identical live/interp/recomp:',tl==ti==tr, '| interp==recomp tx:',ti==tr)
# cable integrity: bytes A sent == bytes B received and vice versa
def data(f,k): return [l.split()[3] if k=='R' else l.split()[2] for l in rd(f) if l[0]==k and (k=='T' or l.split()[2]=='0')]
a_t=data('build/rec_${tag}_a.txt','T'); b_r=data('build/rec_${tag}_b.txt','R'); b_t=data('build/rec_${tag}_b.txt','T'); a_r=data('build/rec_${tag}_a.txt','R')
print('${tag} cable: A sent',len(a_t),'B received',len(b_r),'prefix-equal',b_r==a_t[:len(b_r)],'| B sent',len(b_t),'A received',len(a_r),'prefix-equal',a_r==b_t[:len(a_r)])
PY
