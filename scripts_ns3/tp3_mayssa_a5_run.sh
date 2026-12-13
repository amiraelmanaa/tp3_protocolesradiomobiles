#!/bin/bash
# A5 : marche aleatoire 2D, vitesses x graines, UE demarrant a 5 km, trafic saturant DL
OUT=~/tp3/mayssa/a5
SPEEDS="${SPEEDS:-1 10 30 100}"
RUNS="${RUNS:-1 2 3 4 5}"
SIMTIME="${SIMTIME:-60s}"

mkdir -p $OUT
for v in $SPEEDS; do
  for r in $RUNS; do
    echo "== vitesse $v m/s, graine $r"
    rm -f DlRlcStats.txt DlRsrpSinrStats.txt
    ./ns3 run "scratch/tp3_mayssa_a5_randomwalk --ueDistance=5000 --speed=$v --RngRun=$r --interPacketInterval=100us --disableUl=1 --simTime=$SIMTIME" > /dev/null 2>&1
    mkdir -p $OUT/v$v/r$r
    cp DlRlcStats.txt DlRsrpSinrStats.txt $OUT/v$v/r$r/ 2>/dev/null || echo "   (pas de traces)"
  done
done
echo "Termine. Traces dans $OUT"
