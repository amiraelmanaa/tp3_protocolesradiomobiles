import pandas as pd
import numpy as np
import matplotlib.pyplot as plt

df_lte = pd.read_csv("rx_packets_b1_b2.csv")
df_wifi = pd.read_csv("rx_packets_b2_wifi.csv")

bin_size = 0.1
bins = np.arange(0, 45.0 + bin_size, bin_size)

df_lte["Bin"] = pd.cut(df_lte["Time"], bins=bins, labels=bins[:-1])
df_wifi["Bin"] = pd.cut(df_wifi["Time"], bins=bins, labels=bins[:-1])

thr_lte = df_lte.groupby("Bin", observed=False)["Bytes"].sum() * 8 / (bin_size * 1e6)
thr_wifi = df_wifi.groupby("Bin", observed=False)["Bytes"].sum() * 8 / (bin_size * 1e6)
times = thr_lte.index.astype(float)

fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(10, 6), sharex=True)

# Sous-graphe 1 : 100 % LTE seul
ax1.plot(times, thr_lte.values, color="#1f77b4", linewidth=1.6, label="100 % LTE seul (7.0.0.2)")
ax1.set_title("B2 — Comparaison des deux liens pris isolément (fenêtre de 100 ms)")
ax1.set_ylabel("Débit LTE (Mbps)")
ax1.set_ylim(0, 2.5)
ax1.grid(True, linestyle=":", alpha=0.7)
ax1.legend(loc="lower right")

# Sous-graphe 2 : 100 % Wi-Fi seul
ax2.plot(times, thr_wifi.values, color="#ff7f0e", linewidth=1.6, label="100 % Wi-Fi seul (10.0.1.1)")
ax2.set_xlabel("Temps (s)")
ax2.set_ylabel("Débit Wi-Fi (Mbps)")
ax2.set_xlim(0, 45)
ax2.set_ylim(0, 2.5)
ax2.grid(True, linestyle=":", alpha=0.7)
ax2.legend(loc="upper right")

plt.tight_layout()
plt.savefig("fig_b2_emna.png", dpi=150)
print("Figure enregistrée : fig_b2_emna.png")
EOF 
