
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path
from io import StringIO


def load_rlc_stats(filename):
    """Lit les statistiques RLC NS-3 et calcule le débit par intervalle."""

    path = Path(filename)

    if not path.exists():
        raise FileNotFoundError(
            f"Fichier introuvable : {filename}. "
            "Vérifie que la simulation a bien été exécutée."
        )

    lines = path.read_text(encoding="utf-8").splitlines()

    # Recherche de la ligne d'en-tête
    header_index = None

    for i, line in enumerate(lines):
        cleaned = line.lstrip("# ").strip()
        if "start" in cleaned.split() and "RxBytes" in cleaned.split():
            header_index = i
            break

    if header_index is None:
        raise ValueError(f"En-tête introuvable dans {filename}")

    # Conservation de l'en-tête et des lignes de données
    content = [lines[header_index].lstrip("# ").strip()]

    for line in lines[header_index + 1:]:
        line = line.strip()
        if line and not line.startswith("#"):
            content.append(line)

    df = pd.read_csv(
        StringIO("\n".join(content)),
        sep=r"\s+"
    )

    # Conversion des colonnes nécessaires
    for col in ["start", "end", "RxBytes"]:
        df[col] = pd.to_numeric(df[col], errors="coerce")

    df = df.dropna(subset=["start", "end", "RxBytes"])

    # Regroupement des octets reçus par intervalle
    grouped = (
        df.groupby(["start", "end"], as_index=False)["RxBytes"]
        .sum()
    )

    # Débit en Mbit/s
    grouped["time"] = (grouped["start"] + grouped["end"]) / 2
    grouped["throughput"] = (
        grouped["RxBytes"] * 8
        / (grouped["end"] - grouped["start"])
        / 1_000_000
    )

    return grouped


def plot_throughput(filename, title, output):
    data = load_rlc_stats(filename)

    plt.figure(figsize=(9, 5))
    plt.plot(
        data["time"],
        data["throughput"],
        marker="o",
        linewidth=1.8
    )

    plt.title(title)
    plt.xlabel("Temps (s)")
    plt.ylabel("Débit RLC (Mbit/s)")
    plt.grid(True, linestyle="--", alpha=0.6)
    plt.tight_layout()

    plt.savefig(output, dpi=300)
    plt.show()

    print(f"\n{title}")
    print(f"Débit moyen : {data['throughput'].mean():.4f} Mbit/s")
    print(f"Figure enregistrée : {output}")


# Figure 1 : Downlink
plot_throughput(
    "DlRlcStats.txt",
    "Débit RLC Downlink en fonction du temps",
    "A3_Downlink.png"
)

# Figure 2 : Uplink
plot_throughput(
    "UlRlcStats.txt",
    "Débit RLC Uplink en fonction du temps",
    "A3_Uplink.png"
)
