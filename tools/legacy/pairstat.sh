#!/bin/bash
cd /c/Users/Carpool/Desktop/RecoPocket_Project
for k in 1 2 3; do
 for pair in "I ./build/link_nav.exe ./build/link_nav.exe" "R ./build/link_nav_rc.exe ./build/link_nav_rc.exe" "M ./build/link_nav.exe ./build/link_nav_rc.exe"; do
  set -- $pair; echo -n "$1 run$k: "; EA=$2 EB=$3 bash build/runpair.sh $((20+k)) 0 0 0 | tail -n1
 done
done
echo DONE
