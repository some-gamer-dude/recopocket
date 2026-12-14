#!/bin/bash
# recpair.sh TAG ROM FRAMES A_END "BTN_A" "BTN_B" [PORT]  : live pair run, records both consoles (REC/DIGLOG) until >300 F8
cd /c/Users/Carpool/Desktop/RecoPocket_Project
tag=$1; R="$2"; fr=$3; ae=$4; IA="$5"; IB="$6"; port=${7:-49000}
B=$(ls roms/BIOS/*.ngp); export PACE=2 RT_FROM=${RT_FROM:-2400}
for attempt in 1 2 3 4 5 6; do
 (GAME_BTN="$IA" REC=build/rec_${tag}_a.txt DIGLOG=build/dig_${tag}_a.txt ${EA:-./build/link_nav.exe} a $((port+attempt)) "$B" "$R" $fr $ae > build/rr_${tag}_a.txt 2>&1 &)
 sleep 1
 GAME_BTN="$IB" REC=build/rec_${tag}_b.txt DIGLOG=build/dig_${tag}_b.txt ${EB:-./build/link_nav.exe} b $((port+attempt)) "$B" "$R" $fr $ae > build/rr_${tag}_b.txt 2>&1
 sleep 2
 n=$(grep -c "^R [0-9]* 0 F8\|^R [0-9]* 0 248" build/rec_${tag}_a.txt)
 [ "$n" -gt 300 ] && break
done
echo "$tag live: F8 rx(A)=$n attempt=$attempt"; tail -qn1 build/rr_${tag}_a.txt build/rr_${tag}_b.txt
