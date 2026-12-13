import os, glob, math
import pandas as pd
import matplotlib.pyplot as plt

rlc_cols = ["start", "end", "CellId", "IMSI", "RNTI", "LCID", "nTxPDUs", "TxBytes",
            "nRxPDUs", "RxBytes", "delay", "dstd", "dmin", "dmax",
            "PduSize", "pstd", "pmin", "pmax"]
phy_cols = ["time", "cellId", "IMSI", "RNTI", "rsrp", "sinr", "CC"]

def lire(fichier, cols):
    if not os.path.exists(fichier) or os.path.getsize(fichier) == 0:
        return None
    df = pd.read_csv(fichier, sep=r"\s+", skiprows=1, names=cols, usecols=range(len(cols)))
    return df if len(df) > 0 else None

lignes = []
for dossier in glob.glob("d*"):
    d = int(dossier[1:])
    rlc = lire(f"{dossier}/DlRlcStats.txt", rlc_cols)
    phy = lire(f"{dossier}/DlRsrpSinrStats.txt", phy_cols)
    if phy is not None:
        rsrp_dbm = 10 * math.log10(phy["rsrp"].mean() * 1000)   # W -> dBm
        sinr_db = 10 * math.log10(phy["sinr"].mean())           # lineaire -> dB
    else:
        rsrp_dbm = sinr_db = float("nan")
    if rlc is None:
        debit = 0.0                                             # aucune donnee transmise
    else:
        rlc = rlc[rlc["start"] >= 1.0]                          # on ignore le demarrage
        debit = rlc["RxBytes"].sum() * 8 / (rlc["end"] - rlc["start"]).sum() / 1e6
    lignes.append((d, debit, rsrp_dbm, sinr_db))

res = pd.DataFrame(lignes, columns=["distance_m", "debit_mbps", "rsrp_dbm", "sinr_db"])
res = res.sort_values("distance_m").reset_index(drop=True)
print(res.round(2).to_string(index=False))
res.to_csv("a4_resultats.csv", index=False)

fig, ax = plt.subplots(1, 3, figsize=(15, 4.5))
ax[0].plot(res["distance_m"] / 1000, res["debit_mbps"], marker="o", color="tab:blue")
ax[0].set_xlabel("Distance UE-eNodeB (km)"); ax[0].set_ylabel("Débit RLC DL (Mbit/s)")
ax[0].set_title("Débit en fonction de la distance")
ax[1].semilogx(res["distance_m"], res["rsrp_dbm"], marker="s", color="tab:green")
ax[1].set_xlabel("Distance UE-eNodeB (m, échelle log)"); ax[1].set_ylabel("RSRP (dBm)")
ax[1].set_title("RSRP en fonction de la distance")
ax[2].plot(res["sinr_db"], res["debit_mbps"], marker="^", color="tab:red")
ax[2].set_xlabel("SINR (dB)"); ax[2].set_ylabel("Débit RLC DL (Mbit/s)")
ax[2].set_title("Débit en fonction du SINR")
for a in ax: a.grid(True, alpha=0.3)
plt.tight_layout()
plt.savefig("fig_a4_mayssa.png", dpi=200, bbox_inches="tight")
plt.show()
