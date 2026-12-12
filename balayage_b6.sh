#!/bin/bash
# Balayage B6 : rayon x vitesse x graines
OUT=tp3/aziza/results/b6_resultats.csv
echo "radius,speed,run,bytes_lte,bytes_wifi,offload_rate,nb_switch" > $OUT

for radius in 20 30 40 50 60; do
  for speed in 2.5 5 10; do
    for run in 1 2 3 4 5; do
      echo "radius=$radius speed=$speed run=$run"
      ./ns3 run --no-build "tp3_aziza_b6_balayage --radius=$radius --speed=$speed --run=$run" \
        | grep "^RESULT" | sed 's/^RESULT;//; s/;/,/g' >> $OUT
    done
  done
done
echo "Terminé : $OUT"
