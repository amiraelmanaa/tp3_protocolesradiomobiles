import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

t, rssi, prev = [], [], None
for line in open("tp3/aziza/results/b7_rssi_trace.csv"):
    _, ts, d, r = line.strip().split(";")
    r = float(r)
    if r <= -150 or r == prev:      # pas de mesure, ou valeur figée (périmée)
        prev = r
        continue
    prev = r
    t.append(float(ts)); rssi.append(r)

fig, ax = plt.subplots(1, 2, figsize=(11, 4.2))
ax[0].plot(t, rssi, "o-", ms=3)
ax[0].axhline(-78.7, ls="--", c="g", label="entrée −78,7 dBm")
ax[0].axhline(-81.5, ls="--", c="r", label="sortie −81,5 dBm")
ax[0].axvline(12.5, c="g", alpha=.4); ax[0].axvline(30, c="r", alpha=.4)
ax[0].set_xlabel("Temps (s)"); ax[0].set_ylabel("RSSI WiFi (dBm)")
ax[0].set_title("RSSI mesuré et bascules (run 1)"); ax[0].legend(); ax[0].grid(alpha=.3)

noms = ["Distance\n50 m", "Distance\n40/60 m", "RSSI"]
perdus = [0, 466, 0]
ax[1].bar(noms, perdus, color=["tab:blue", "tab:orange", "tab:green"])
ax[1].set_ylabel("Paquets perdus (sur 10 500 émis)")
ax[1].set_title("Pertes selon le critère (moyenne de 5 graines)")
ax[1].grid(axis="y", alpha=.3)
plt.tight_layout()
plt.savefig("tp3/aziza/results/fig_b7_aziza.png", dpi=200)
print("OK")
