#!/bin/bash
# runhash.sh TAG EXE_A EXE_B : pair run (zero added latency); compares per-F8-count framebuffer digests of the two consoles
cd /c/Users/Carpool/Desktop/RecoPocket_Project
tag=$1; EA=$2; EB=$3
B=$(ls roms/BIOS/*.ngp); R="roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc"
BASE="1450:16:6,1500:2:6,1540:16:6"; for f in $(seq 1700 80 2300); do BASE="$BASE,$f:16:6"; done
IA="$BASE"; IB="$BASE"; for f in $(seq 2500 40 4400); do IA="$IA,$f:8:25,$((f+10)):16:4"; IB="$IB,$((f+20)):4:25,$((f+25)):32:4"; done
export PACE=2 RT_FROM=2400
for attempt in 1 2 3 4 5 6 7 8; do
 (GAME_BTN="$IA" HASHLOG=build/hl_${tag}_a.txt $EA a $((48000+attempt+${#tag}*7)) "$B" "$R" 4000 1390 > build/hs_${tag}_a.txt 2>&1 &)
 sleep 1
 GAME_BTN="$IB" HASHLOG=build/hl_${tag}_b.txt $EB b $((48000+attempt+${#tag}*7)) "$B" "$R" 4000 1390 > build/hs_${tag}_b.txt 2>&1
 sleep 3
 python -X utf8 - <<PY
a=dict(l.split() for l in open('build/hl_${tag}_a.txt')); b=dict(l.split() for l in open('build/hl_${tag}_b.txt'))
ks=[k for k in a if k in b and int(k)>0]
eq=sum(a[k]==b[k] for k in ks)
open('build/hs_ok.txt','w').write('1' if len(ks)>300 else '0')
print('$tag attempt $attempt: common F8 counts',len(ks),'identical digests',eq,'(%.2f%%)'%(100.0*eq/max(1,len(ks))))
PY
 [ "$(cat build/hs_ok.txt)" = 1 ] && break
done
