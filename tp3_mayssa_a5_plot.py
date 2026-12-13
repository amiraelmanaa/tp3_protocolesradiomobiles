import os, glob, math, re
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
for dossier in sorted(glob.glob("v*/r*")):
    m = re.match(r"v(\d+)/r(\d+)", dossier)
    v, r = int(m.group(1)), int(m.group(2))
    rlc = lire(f"{dossier}/DlRlcStats.txt", rlc_cols)
    phy = lire(f"{dossier}/DlRsrpSinrStats.txt", phy_cols)
    if rlc is None:
        print("pas de donnees RLC :", dossier)
        continue
    rlc = rlc[rlc["start"] >= 1.0].copy()
    rlc["debit"] = rlc["RxBytes"] * 8 / (rlc["end"] - rlc["start"]) / 1e6
    debit_moy = rlc["RxBytes"].sum() * 8 / (rlc["end"] - rlc["start"]).sum() / 1e6
    debit_std = rlc["debit"].std()
    rsrp = 10 * math.log10(phy["rsrp"].mean() * 1000) if phy is not None else float("nan")
    lignes.append((v, r, debit_moy, debit_std, rsrp))

runs = pd.DataFrame(lignes, columns=["vitesse", "graine", "debit_moy", "debit_std_temps", "rsrp_dbm"])
runs.to_csv("a5_runs.csv", index=False)
print(runs.round(2).to_string(index=False))

g = runs.groupby("vitesse").agg(
    debit_moy=("debit_moy", "mean"), debit_moy_std=("debit_moy", "std"),
    stab_moy=("debit_std_temps", "mean"), stab_std=("debit_std_temps", "std"),
    rsrp_moy=("rsrp_dbm", "mean"), n=("graine", "count")).reset_index()
g.to_csv("a5_resume.csv", index=False)
print("\nRESUME (moyenne et ecart-type sur les graines)")
print(g.round(2).to_string(index=False))

fig, ax = plt.subplots(1, 2, figsize=(11, 4.5))
ax[0].errorbar(g["vitesse"], g["debit_moy"], yerr=g["debit_moy_std"], marker="o", capsize=4)
ax[0].set_xscale("log"); ax[0].set_xlabel("Vitesse de l'UE (m/s)")
ax[0].set_ylabel("Débit RLC DL moyen (Mbit/s)")
ax[0].set_title("Débit moyen selon la vitesse (moy ± écart-type, 5 graines)")
ax[1].errorbar(g["vitesse"], g["stab_moy"], yerr=g["stab_std"], marker="s", color="tab:red", capsize=4)
ax[1].set_xscale("log"); ax[1].set_xlabel("Vitesse de l'UE (m/s)")
ax[1].set_ylabel("Écart-type du débit dans le temps (Mbit/s)")
ax[1].set_title("Variabilité du débit selon la vitesse")
for a in ax: a.grid(True, alpha=0.3)
plt.tight_layout()
plt.savefig("fig_a5_mayssa.png", dpi=200, bbox_inches="tight")
plt.show() 
