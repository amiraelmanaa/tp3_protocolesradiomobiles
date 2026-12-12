import csv, statistics as st
from collections import defaultdict

data = defaultdict(list)
sw = defaultdict(list)
with open("tp3/aziza/results/b6_resultats.csv") as f:
    for r in csv.DictReader(f):
        k = (float(r["radius"]), float(r["speed"]))
        data[k].append(float(r["offload_rate"]))
        sw[k].append(int(r["nb_switch"]))

print("rayon(m) ; vitesse(m/s) ; n ; taux_moyen ; ecart_type ; bascules_moy")
for k in sorted(data):
    v = data[k]
    sd = st.stdev(v) if len(v) > 1 else 0.0
    print(f"{k[0]:.0f} ; {k[1]} ; {len(v)} ; {st.mean(v):.4f} ; {sd:.4f} ; {st.mean(sw[k]):.1f}")
