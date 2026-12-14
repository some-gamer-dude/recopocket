#!/bin/bash
# runlat2.sh IDX DELAY_MS JITTER_MS DROP_N  (delay applied inside both consoles' cable code after first F8)
cd /c/Users/Carpool/Desktop/RecoPocket_Project
i=$1
for attempt in 1 2 3 4 5 6 7 8 9 10 11 12; do
j=$((i*10+attempt))
B=$(ls roms/BIOS/*.ngp); R="roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc"
mkdir -p build/shots/lt$j
BASE="1450:16:6,1500:2:6,1540:16:6"; for f in $(seq 1700 80 2300); do BASE="$BASE,$f:16:6"; done
IA="$BASE"; IB="$BASE"; for f in $(seq 2500 40 4400); do IA="$IA,$f:8:25,$((f+10)):16:4"; IB="$IB,$((f+20)):4:25,$((f+25)):32:4"; done
export PACE=2 RT_FROM=2400 LINK_DELAY_MS=$2 LINK_JITTER_MS=$3 LINK_DROP_N=$4 LINK_TRACE=1
(GAME_BTN="$IA" SNAP="build/shots/lt$j/a:3000,3500,3900" ./build/link_nav.exe a $((47800+j)) "$B" "$R" 4000 1390 > build/lt${j}_a.txt 2>&1 &)
sleep 1
GAME_BTN="$IB" SNAP="build/shots/lt$j/b:3000,3500,3900" ./build/link_nav.exe b $((47800+j)) "$B" "$R" 4000 1390 > build/lt${j}_b.txt 2>&1
sleep 3
python -X utf8 - <<PY
import collections
r=[]
for n in 'ab':
    L=[l.split() for l in open('build/lt${j}_%s.txt'%n) if l.startswith(('tx data','rx data'))]
    c=collections.Counter(x[2] for x in L); r.append((len(L),c.get('F8',0)))
last=[open('build/lt${j}_%s.txt'%n).read().strip().splitlines()[-1] for n in 'ab']
ok=r[0][1]>300
print('attempt $attempt delay $2 jitter $3 drop $4:', last, 'F8 bytes a/b', r[0][1], r[1][1])
open('build/lt_ok.txt','w').write('1' if ok else '0')
PY
[ "$(cat build/lt_ok.txt)" = 1 ] && break
done
