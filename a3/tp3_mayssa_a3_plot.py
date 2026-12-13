import pandas as pd
import matplotlib.pyplot as plt

cols = ["start", "end", "CellId", "IMSI", "RNTI", "LCID",
        "nTxPDUs", "TxBytes", "nRxPDUs", "RxBytes", "delay"]

def lire(fichier):
    # la 1re ligne est l'en-tête commençant par %, on la saute
    df = pd.read_csv(fichier, sep=r"\s+", skiprows=1,
                     usecols=range(11), names=cols)
    df["t"] = (df["start"] + df["end"]) / 2          # milieu de l'intervalle
    df["debit_mbps"] = df["RxBytes"] * 8 / (df["end"] - df["start"]) / 1e6
    return df

dl = lire("DlRlcStats.txt")
ul = lire("UlRlcStats.txt")

print("Débit moyen DL : %.3f Mbps" % dl["debit_mbps"].mean())
print("Débit moyen UL : %.3f Mbps" % ul["debit_mbps"].mean())
print("Délai RLC moyen DL : %.2f ms" % (dl["delay"].mean() * 1000))
print("Délai RLC moyen UL : %.2f ms" % (ul["delay"].mean() * 1000))

theorique = 100 * 1056 * 8 / 1e6   # 100 paquets/s x 1056 octets

plt.figure(figsize=(9, 5))
plt.plot(dl["t"], dl["debit_mbps"], color="tab:blue", linestyle="-",
         linewidth=3, marker="o", markersize=8, label="Downlink (DL)")
plt.plot(ul["t"], ul["debit_mbps"], color="tab:orange", linestyle="--",
         linewidth=1.8, marker="s", markersize=4, label="Uplink (UL)")
plt.axhline(theorique, color="gray", linestyle=":", linewidth=1.5,
            label="Débit offert théorique (%.4f Mbit/s)" % theorique)
plt.text(5, 0.5, "DL et UL superposés :\nmoyenne DL = %.3f Mbit/s\nmoyenne UL = %.3f Mbit/s"
         % (dl["debit_mbps"].mean(), ul["debit_mbps"].mean()),
         ha="center", fontsize=10,
         bbox=dict(boxstyle="round", fc="white", ec="gray"))
plt.xlabel("Temps (s)")
plt.ylabel("Débit RLC (Mbit/s)")
plt.title("A3 : débit RLC DL et UL en fonction du temps")
plt.ylim(0, 1.2)
plt.grid(True, alpha=0.3)
plt.legend(loc="upper right")
plt.savefig("fig_a3_mayssa.png", dpi=200, bbox_inches="tight")
dl.to_csv("a3_debit_dl.csv", index=False)
ul.to_csv("a3_debit_ul.csv", index=False)
plt.show()
