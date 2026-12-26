"""Create the R figure from the same checked measurements as results.md."""

import sys
from pathlib import Path
from statistics import mean

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

from analyse import MARGIN, SCALE, SEEDS, TARGET, configurations, read_data


def draw(folder):
    runs, _ = read_data(folder)
    depths = [q for us, policy, q in configurations(runs) if us == SCALE and policy == "priority"]
    fig, (tail, components) = plt.subplots(1, 2, figsize=(10.6, 4.3), layout="constrained")
    fig.suptitle("DMA priority with six CPUs and one DMA engine", weight="bold", fontsize=15)
    tail.axhspan(0, TARGET - MARGIN, color="#e0f2ec")
    tail.axhline(TARGET, color="#983e23", linestyle="--", label="40-cycle deadline")
    tail.axhline(TARGET - MARGIN, color="#11644b", linewidth=1, label="38-cycle cutoff")
    for seed, colour, marker in zip(SEEDS, ("#12465c", "#b75515", "#61468f"), ("o", "^", "s")):
        times = [runs[SCALE, "priority", q, seed]["DMA latency", "p95_cycles"] for q in depths]
        tail.scatter([q + (seed - 1) * 0.18 for q in depths], times, color=colour,
                     marker=marker, s=34, zorder=3, label=f"Seed {seed}")
    tail.set(title="95th percentile by seed", ylabel="DMA latency (cycles)", ylim=(0, None))
    tail.legend(loc="lower left", frameon=False, fontsize=8, ncols=2)

    def averages(scope, metric):
        return [mean(runs[SCALE, "priority", q, s][scope, metric] for s in SEEDS) for q in depths]

    total = averages("DMA latency", "mean_cycles")
    queue = averages("DMA0", "mean_queueing_cycles")
    residence = averages("DMA0", "mean_residence_cycles")
    service = [t - w for t, w in zip(total, queue)]
    admission = [w - r for w, r in zip(queue, residence)]
    components.bar(depths, service, color="#145f72", label="Service")
    components.bar(depths, residence, bottom=service, color="#7bbdb5", label="Residence")
    components.bar(depths, admission, bottom=[t - a for t, a in zip(total, admission)],
                   color="#df8d46", label="Admission")
    components.set(title="Mean latency by stage", ylabel="DMA latency (cycles)", ylim=(0, max(total) * 1.2))
    components.legend(loc="upper center", frameon=False, fontsize=8, ncols=3)
    for ax in (tail, components):
        ax.set(xticks=depths, xlabel="Queue depth (slots)", xlim=(0.5, max(depths) + 0.5))
        ax.spines[["top", "right"]].set_visible(False)
        ax.set_axisbelow(True)
        ax.grid(axis="y", alpha=0.22)
    fig.supxlabel("1,250 µs per cycle · 8,000 measured cycles per run · Equal weight per seed",
                  fontsize=10, color="#374151")
    fig.savefig(folder / "depth.png", dpi=190)
    plt.close(fig)


if __name__ == "__main__":
    draw(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent)
