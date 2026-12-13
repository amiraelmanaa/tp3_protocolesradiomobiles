import numpy as np
import pandas as pd

NOMINAL  = 2.0            # Mbps
THRESH   = 0.5 * NOMINAL  # seuil de la définition : 1,0 Mbps
WIN      = 0.100          # fenêtre glissante : 100 ms
STEP     = 0.001          # pas d'évaluation : 1 ms
ZONE     = 0.200          # zone d'observation : ±200 ms
PKT_BITS = 1024 * 8       # 8192 bits par paquet

tx = pd.read_csv("tx_seq_b4.csv")
rx = pd.read_csv("rx_seq_b4.csv").sort_values("RxTime", kind="mergesort").reset_index(drop=True)
sw = pd.read_csv("switches_b4.csv")

rx["DelayMs"] = (rx.RxTime - rx.TxTime) * 1000.0
rx["Reordered"] = rx.Seq.values < np.maximum.accumulate(rx.Seq.values)
rxt = rx.RxTime.values

# Débit glissant sur 100 ms, évalué toutes les 1 ms
tgrid = np.arange(1.2, 45.0, STEP)
n = (
    np.searchsorted(rxt, tgrid, side="right")
    - np.searchsorted(rxt, tgrid - WIN, side="right")
)
rate = n * PKT_BITS / WIN / 1e6

# Silences entre paquets reçus consécutifs
gaps = np.diff(rxt) * 1000.0
gt = rxt[1:]
base = (gt > 2.0) & (np.abs(gt - 10.5) > 1.0) & (np.abs(gt - 30.0) > 1.0)

print(
    f"Référence hors bascules : silence max = {gaps[base].max():.2f} ms | "
    f"délai moyen LTE = {rx[rx.Interface == 0].DelayMs.mean():.1f} ms, "
    f"WiFi = {rx[rx.Interface == 1].DelayMs.mean():.1f} ms"
)

missing = tx[~tx.Seq.isin(rx.Seq)]
print(
    f"Paquets jamais reçus : {len(missing)} "
    f"(émis entre {missing.TxTime.min():.3f} s et {missing.TxTime.max():.3f} s)\n"
)

rows = []
for _, s in sw.iterrows():
    t0 = s.Time
    old, new = (0, 1) if s.Event == "LTE_TO_WIFI" else (1, 0)
    lo, hi = t0 - ZONE, t0 + ZONE

    # a) Durée sous 50 % du nominal (±1 s autour de la bascule)
    m = (tgrid >= t0 - 1.0) & (tgrid <= t0 + 1.0)
    duree_ms = np.sum(rate[m] < THRESH) * STEP * 1000.0
    rate_min = rate[m].min()

    # b) Pertes, pic de délai, désordre (paquets émis dans la zone ±200 ms)
    sent = tx[(tx.TxTime >= lo) & (tx.TxTime <= hi)]
    lost = int((~sent.Seq.isin(rx.Seq)).sum())
    rcv = rx[(rx.TxTime >= lo) & (rx.TxTime <= hi)]
    peak = rcv.DelayMs.max()
    reord = int(rcv.Reordered.sum())

    # c) Échelle microscopique du paquet
    last_old = rx[(rx.Interface == old) & (rx.TxTime < t0)].RxTime.max()
    first_new = rx[(rx.Interface == new) & (rx.TxTime >= t0)].RxTime.min()
    zg = (gt >= lo) & (gt <= hi)

    rows.append({
        "Bascule": s.Event,
        "t_s": t0,
        "Interruption_ms": round(duree_ms, 1),
        "Debit_min_Mbps": round(rate_min, 3),
        "Pertes_zone": lost,
        "Pic_delai_ms": round(peak, 2),
        "Desordonnes": reord,
        "Dernier_rx_ancien_s": round(last_old, 6),
        "Premier_rx_nouveau_s": round(first_new, 6),
        "Ecart_transition_ms": round((first_new - last_old) * 1000.0, 2),
        "Silence_max_zone_ms": round(gaps[zg].max(), 2),
    })

res = pd.DataFrame(rows)
print(res.T.to_string(header=False))
res.to_csv("b4_resultats_emna.csv", index=False)

# Complément 1 : référence en régime normal
steady = (tgrid > 2) & (np.abs(tgrid - 10.5) > 1) & (np.abs(tgrid - 30.0) > 1)
print(f"\nDébit glissant min hors bascules : {rate[steady].min():.3f} Mbps")

far = (rx.TxTime > 2) & ((rx.TxTime - 10.5).abs() > 1) & ((rx.TxTime - 30.0).abs() > 1)
print(rx[far].groupby("Interface").DelayMs.agg(["mean", "max"]))
