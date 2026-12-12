import csv, statistics as st
from collections import defaultdict
TOTAL = 10750976
sw, rate, loss = defaultdict(list), defaultdict(list), defaultdict(list)
with open("tp3/aziza/results/b7_resultats.csv") as f:
    for r in csv.DictReader(f):
        m = r["mode"]
        sw[m].append(int(r["nb_switch"]))
        rate[m].append(float(r["offload_rate"]))
        loss[m].append((TOTAL - int(r["bytes_lte"]) - int(r["bytes_wifi"])) / 1024)
print("critere ; n ; bascules(moy ± ecart) ; taux_moy ; paquets_perdus_moy")
for m in ["dist", "disthyst", "rssi"]:
    sd = st.stdev(sw[m]) if len(sw[m]) > 1 else 0.0
    print(f"{m} ; {len(sw[m])} ; {st.mean(sw[m]):.1f} ± {sd:.2f} ; {st.mean(rate[m]):.4f} ; {st.mean(loss[m]):.0f}")
