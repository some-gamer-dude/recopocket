#!/bin/bash
# runmode.sh IDX EXE_A EXE_B   (zero latency, 1 ms pacing)
cd /c/Users/Carpool/Desktop/RecoPocket_Project
i=$1; EA=$2; EB=$3
B=$(ls roms/BIOS/*.ngp); R="roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc"
mkdir -p build/shots/md$i
BASE="1450:16:6,1500:2:6,1540:16:6"; for f in $(seq 1700 80 2300); do BASE="$BASE,$f:16:6"; done
IA="$BASE"; IB="$BASE"; for f in $(seq 2500 40 4400); do IA="$IA,$f:8:25,$((f+10)):16:4"; IB="$IB,$((f+20)):4:25,$((f+25)):32:4"; done
export PACE=2 RT_FROM=2400
(GAME_BTN="$IA" SNAP="build/shots/md$i/a:3000,3600,4200,4480" $EA a $((47300+i)) "$B" "$R" 4500 1390 > build/md${i}_a.txt 2>&1 &)
sleep 1
GAME_BTN="$IB" SNAP="build/shots/md$i/b:3000,3600,4200,4480" $EB b $((47300+i)) "$B" "$R" 4500 1390 > build/md${i}_b.txt 2>&1
sleep 3; tail -qn2 build/md${i}_a.txt build/md${i}_b.txt
