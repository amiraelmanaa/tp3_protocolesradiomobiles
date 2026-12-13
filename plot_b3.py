import pandas as pd
import numpy as np
import matplotlib.pyplot as plt

df = pd.read_csv("rx_packets_b3.csv")
switches = pd.read_csv("switches_b3.csv")

bin_size = 0.1
bins = np.arange(0, 45.0 + bin_size, bin_size)
df["Bin"] = pd.cut(df["Time"], bins=bins, labels=bins[:-1])

thr_lte = df[df["Interface"] == 0].groupby("Bin", observed=False)["Bytes"].sum() * 8 / (bin_size * 1e6)
thr_wifi = df[df["Interface"] == 1].groupby("Bin", observed=False)["Bytes"].sum() * 8 / (bin_size * 1e6)
times = thr_lte.index.astype(float)

plt.figure(figsize=(10, 5))
plt.plot(times, thr_lte.values, label="Débit via LTE (7.0.0.2)", color="#1f77b4", linewidth=1.6)
plt.plot(times, thr_wifi.values, label="Débit via Wi-Fi (10.0.1.1)", color="#ff7f0e", linewidth=1.6)

for _, row in switches.iterrows():
    color = "green" if row["Event"] == "LTE_TO_WIFI" else "red"
    label = f"{row['Event']} (t = {row['Time']:.1f} s, d = {row['Distance']:.1f} m)"
    plt.axvline(x=row["Time"], color=color, linestyle="--", linewidth=1.8, label=label)

plt.title("B3 — Débit reçu en fonction du temps (Offloading à seuil unique 50 m)")
plt.xlabel("Temps (s)")
plt.ylabel("Débit reçu (Mbps)")
plt.xlim(0, 45)
plt.ylim(0, 2.5)
plt.grid(True, linestyle=":", alpha=0.7)
plt.legend(loc="lower right")
plt.tight_layout()
plt.savefig("fig_b3_emna.png", dpi=150)
print("Figure enregistrée : fig_b3_emna.png")
