#!/bin/bash
# runlat.sh IDX ONEWAY_MS JITTER_MS
cd /c/Users/Carpool/Desktop/RecoPocket_Project
i=$1; ow=$2; jt=$3
B=$(ls roms/BIOS/*.ngp); R="roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc"
mkdir -p build/shots/lat$i
BASE="1450:16:6,1500:2:6,1540:16:6"; for f in $(seq 1700 80 2300); do BASE="$BASE,$f:16:6"; done
IA="$BASE"; IB="$BASE"; for f in $(seq 2500 40 3300); do IA="$IA,$f:8:25,$((f+10)):16:4"; IB="$IB,$((f+20)):4:25,$((f+25)):32:4"; done
export PACE=2 RT_FROM=2400
if [ "$ow" = "0" ]; then PB=$((47100+i)); else python tools/link_proxy.py $((47200+i)) $((47100+i)) $ow $jt > build/lat${i}_proxy.txt 2>&1 & PB=$((47200+i)); sleep 0.5; fi
(GAME_BTN="$IA" SNAP="build/shots/lat$i/a:3000,3500,3900" ./build/link_nav.exe a $((47100+i)) "$B" "$R" 4000 1390 > build/lat${i}_a.txt 2>&1 &)
sleep 1
GAME_BTN="$IB" SNAP="build/shots/lat$i/b:3000,3500,3900" ./build/link_nav.exe b $PB "$B" "$R" 4000 1390 > build/lat${i}_b.txt 2>&1
sleep 2
