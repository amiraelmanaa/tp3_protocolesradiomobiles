#!/bin/bash
# A4 : une simulation par distance, trafic saturant (100 us ~ 84 Mbit/s offerts), DL seul
OUT=~/tp3/mayssa/a4s
DISTS="100 1000 5000 10000 20000 30000 40000 50000"

mkdir -p $OUT
for d in $DISTS; do
  echo "== distance $d m"
  rm -f DlRlcStats.txt DlRsrpSinrStats.txt      # evite de copier des traces d'un run precedent
  ./ns3 run "scratch/tp3_mayssa_a4_distance --ueDistance=$d --interPacketInterval=100us --disableUl=1 --simTime=5s" > /dev/null 2>&1
  mkdir -p $OUT/d$d
  cp DlRlcStats.txt DlRsrpSinrStats.txt $OUT/d$d/ 2>/dev/null || echo "   (pas de traces a $d m)"
done
echo "Termine. Traces dans $OUT"
