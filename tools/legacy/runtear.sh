#!/bin/bash
# runtear.sh MODE : kill | pull
cd /c/Users/Carpool/Desktop/RecoPocket_Project
M=$1; B=$(ls roms/BIOS/*.ngp); R="roms/Neo Geo Pocket Color/Last Blade, The - Beyond the Destiny (USA, Europe).ngc"
BASE="1450:16:6,1500:2:6,1540:16:6"; for f in $(seq 1700 80 2300); do BASE="$BASE,$f:16:6"; done
export PACE=2 RT_FROM=2400 GAME_BTN="$BASE"
P=47400; A=47400
if [ $M = pull ]; then python tools/link_proxy.py 47401 47400 0 0 22 > build/tear_proxy.txt 2>&1 & PX=$!; P=47401; fi
./build/link_nav.exe a 47400 "$B" "$R" 3200 1390 > build/tear_a.txt 2>&1 & PA=$!
sleep 1
./build/link_nav.exe b $P "$B" "$R" 3200 1390 > build/tear_b.txt 2>&1 & PB=$!
if [ $M = kill ]; then sleep 14; kill -9 $PB 2>/dev/null; echo "killed b at 14 s"; fi
T0=$(date +%s)
wait $PA; echo "a exit code $? after $(( $(date +%s) - T0 )) s since kill/start-wait"
if [ $M = pull ]; then wait $PB; echo "b exit code $?"; wait $PX 2>/dev/null; cat build/tear_proxy.txt; fi
tail -n1 build/tear_a.txt; tail -n1 build/tear_b.txt
