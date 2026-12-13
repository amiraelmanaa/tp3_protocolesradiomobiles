import os, re, math
import pandas as pd
import matplotlib.pyplot as plt

rlc_cols = ["start", "end", "CellId", "IMSI", "RNTI", "LCID", "nTxPDUs", "TxBytes",
            "nRxPDUs", "RxBytes", "delay", "dstd", "dmin", "dmax",
            "PduSize", "pstd", "pmin", "pmax"]
phy_cols = ["time", "cellId", "IMSI", "RNTI", "rsrp", "sinr", "CC"]

def lire(f, cols):
    return pd.read_csv(f, sep=r"\s+", skiprows=1, names=cols, usecols=range(len(cols)))

# instant du handover lu dans la sortie du programme
txt = open("a6_handover.txt").read()
t_start = float(re.search(r"HANDOVER_START t=([\d.]+)", txt).group(1))
t_end = float(re.search(r"HANDOVER_END_OK t=([\d.]+)", txt).group(1))
print("Handover : debut %.4f s, fin %.4f s, duree %.1f ms" % (t_start, t_end, (t_end - t_start) * 1000))

# debit RLC par intervalle (somme sur les cellules)
rlc = lire("DlRlcStats.txt", rlc_cols)
deb = rlc.groupby(["start", "end"], as_index=False)[["TxBytes", "RxBytes"]].sum()
deb["t"] = (deb["start"] + deb["end"]) / 2
deb["debit"] = deb["RxBytes"] * 8 / (deb["end"] - deb["start"]) / 1e6

# RSRP et SINR par cellule, moyennes sur des bins de 0,25 s (moyenne en watts)
phy = lire("DlRsrpSinrStats.txt", phy_cols)
phy["bin"] = (phy["time"] // 0.25) * 0.25 + 0.125
g = phy.groupby(["bin", "cellId"], as_index=False)[["rsrp", "sinr"]].mean()
g["rsrp_dbm"] = 10 * g["rsrp"].apply(lambda w: math.log10(w * 1000))
g["sinr_db"] = 10 * g["sinr"].apply(math.log10)

# valeurs avant / apres (fenetre de 2 s, intervalle contenant le handover exclu)
W = 2.0
ho = deb[(deb["start"] <= t_start) & (deb["end"] > t_start)]
avant = deb[(deb["end"] <= ho["start"].iloc[0]) & (deb["start"] >= t_start - W - 0.25) & (deb["start"] >= 1.0)]
apres = deb[(deb["start"] >= ho["end"].iloc[0]) & (deb["end"] <= t_start + W + 0.25)]
print("\nDebit RLC DL (intervalles de 0,25 s) :")
print("  avant (%d intervalles)  : %.2f Mbit/s" % (len(avant), avant["debit"].mean()))
print("  intervalle du handover [%.2f ; %.2f] : %.2f Mbit/s" % (ho["start"].iloc[0], ho["end"].iloc[0], ho["debit"].iloc[0]))
print("  apres (%d intervalles)  : %.2f Mbit/s" % (len(apres), apres["debit"].mean()))
print("  minimum global apres t=1 s : %.2f Mbit/s a t=%.2f s" % (deb[deb.start >= 1.0]["debit"].min(), deb.loc[deb[deb.start >= 1.0]["debit"].idxmin(), "t"]))

av = phy[(phy["time"] >= t_start - W) & (phy["time"] < t_start)]
ap = phy[(phy["time"] > t_end) & (phy["time"] <= t_end + W)]
def dbm(w): return 10 * math.log10(w * 1000)
print("\nRSRP / SINR mesures (cellule servante) :")
print("  avant : cellule(s) %s, RSRP = %.2f dBm, SINR = %.2f dB" % (sorted(av.cellId.unique()), dbm(av.rsrp.mean()), 10*math.log10(av.sinr.mean())))
print("  apres : cellule(s) %s, RSRP = %.2f dBm, SINR = %.2f dB" % (sorted(ap.cellId.unique()), dbm(ap.rsrp.mean()), 10*math.log10(ap.sinr.mean())))
print("\nLignes PHY par cellule :", phy.groupby("cellId").size().to_dict())

deb.to_csv("a6_debit.csv", index=False)
g.to_csv("a6_rsrp.csv", index=False)

fig, ax = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
ax[0].plot(deb["t"], deb["debit"], marker="o", markersize=3, color="tab:blue")
ax[0].set_ylabel("Débit RLC DL (Mbit/s)")
ax[0].set_title("A6 : débit et RSRP autour du handover")
for c, col in zip(sorted(g["cellId"].unique()), ["tab:green", "tab:orange", "tab:purple"]):
    s = g[g["cellId"] == c]
    ax[1].plot(s["bin"], s["rsrp_dbm"], marker="s", markersize=3, color=col, label="Cellule %d" % c)
ax[1].set_ylabel("RSRP (dBm)"); ax[1].set_xlabel("Temps (s)"); ax[1].legend()
for a in ax:
    a.axvline(t_start, color="red", linestyle="--", label="Handover (%.2f s)" % t_start)
    a.grid(True, alpha=0.3)
ax[0].legend(loc="lower left")
plt.tight_layout()
plt.savefig("fig_a6_mayssa.png", dpi=200, bbox_inches="tight")
plt.show()

