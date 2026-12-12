#!/bin/bash
OUT=tp3/aziza/results/b7_resultats.csv
echo "mode,radius,speed,run,bytes_lte,bytes_wifi,offload_rate,nb_switch" > $OUT
for mode in dist disthyst rssi; do
  for run in 1 2 3 4 5; do
    echo "mode=$mode run=$run"
    line=$(./ns3 run --no-build "tp3_aziza_b7_rssi --mode=$mode --radius=50 --speed=5 --run=$run" \
      | grep "^RESULT" | sed 's/^RESULT;//; s/;/,/g')
    echo "$mode,$line" >> $OUT
  done
done
echo "Terminé : $OUT"
