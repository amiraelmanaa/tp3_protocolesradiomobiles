import csv, statistics as st
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from collections import defaultdict

d = defaultdict(list)
with open("tp3/aziza/results/b6_resultats.csv") as f:
    for r in csv.DictReader(f):
        d[(float(r["speed"]), float(r["radius"]))].append(float(r["offload_rate"]))

plt.figure(figsize=(7, 4.5))
for speed in sorted({k[0] for k in d}):
    rs = sorted(k[1] for k in d if k[0] == speed)
    m = [st.mean(d[(speed, r)]) for r in rs]
    s = [st.stdev(d[(speed, r)]) for r in rs]
    plt.errorbar(rs, m, yerr=s, marker="o", capsize=3, label=f"{speed:g} m/s")
plt.xlabel("Rayon de bascule (m)")
plt.ylabel("Taux d'offloading (octets WiFi / total)")
plt.title("B6 : taux d'offloading selon le rayon et la vitesse (5 graines)")
plt.grid(True, alpha=0.3)
plt.legend(title="Vitesse UE")
plt.tight_layout()
plt.savefig("tp3/aziza/results/fig_b6_aziza.png", dpi=200)
print("OK")
