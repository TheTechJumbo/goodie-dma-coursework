"""Check and plot the A1/A3 sweep. Requires Matplotlib for rendering."""

import csv
import math
from pathlib import Path
from statistics import mean

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


HERE = Path(__file__).resolve().parent
CPU_COUNTS = range(1, 9)
SEEDS = (0, 1, 2)
CONFIG = {
    "dma_count": "1",
    "queue_depth": "8",
    "policy": "priority",
    "timeout_seconds": "10",
    "cycle_us": "100",
    "bus_width_bytes": "8",
    "segment_0_wait": "6",
    "segment_1_wait": "6",
}
SERIES = {
    "throughput": ("transactions_per_1000_cycles", 1),
    "utilisation_pct": ("bus_utilisation_fraction", 100),
    "bandwidth": ("bandwidth_bytes_per_cycle", 1),
    "measured_amat": ("measured_amat_cycles", 1),
    "formula_amat": ("formula_amat_cycles", 1),
}


def require(condition, context):
    if not condition:
        raise ValueError(context)


def equal(actual, expected, context):
    require(math.isclose(actual, expected, rel_tol=1e-10, abs_tol=1e-10),
            f"{context}: {actual} != {expected}")


def read_runs():
    runs = {}
    with (HERE / "raw.csv").open(newline="") as source:
        for row in csv.DictReader(source):
            key = int(row["cpu_count"]), int(row["seed"])
            require(all(row[name] == val for name, val in CONFIG.items()),
                    f"{key}: unexpected configuration")
            metrics = runs.setdefault(key, {})
            metric = row["scope"], row["metric"]
            require(metric not in metrics, f"{key}: duplicate metric {metric}")
            value = float(row["value"])
            require(math.isfinite(value), f"{key}: invalid {metric}")
            metrics[metric] = value
    require(runs.keys() == {(n, seed) for n in CPU_COUNTS for seed in SEEDS},
            "Expected exactly one run for each of eight CPU counts and three seeds")
    return runs


def validate(key, metrics):
    overall = {name: value for (scope, name), value in metrics.items() if scope == "Overall"}
    n, _ = key
    scopes = ["DMA0", *(f"CPU{i}" for i in range(n))]
    equal(overall["warmup_cycles"], 10000, f"{key}: warm-up")
    window = overall["measured_cycles"]
    equal(window, 90000, f"{key}: measurement window")
    equal(overall["integrity_failures"], 0, f"{key}: integrity failures")
    require(0 < overall["bus_utilisation_fraction"] <= 1, f"{key}: utilisation")
    completed = overall["completed"]
    equal(completed, sum(metrics[scope, "completed"] for scope in scopes),
          f"{key}: per-initiator totals")
    equal(completed, sum(overall[name] for name in ("fills", "write_backs", "dma_reads", "dma_writes")),
          f"{key}: transfer mix")
    equal(overall["transactions_per_1000_cycles"], completed / window * 1000,
          f"{key}: throughput")
    equal(overall["bandwidth_bytes_per_cycle"], 64 * completed / window, f"{key}: bandwidth")
    equal(overall["peak_bytes_per_cycle"], 8, f"{key}: peak bandwidth")
    equal(overall["mean_nominal_service_cycles"], 16, f"{key}: nominal service")
    accesses, misses, dirty = (overall[name] for name in ("accesses", "misses", "dirty_victims"))
    require(accesses >= misses >= dirty >= 0 and accesses > 0,
            f"{key}: inconsistent CPU counts")
    equal(overall["formula_amat_cycles"], 1 + (17 * misses + 16 * dirty) / accesses,
          f"{key}: formula AMAT")
    equal(overall["measured_amat_cycles"],
          1 + misses / accesses * (1 + metrics["CPU latency", "mean_cycles"]),
          f"{key}: measured AMAT")
    return overall


def aggregate(runs):
    summary = []
    for n in CPU_COUNTS:
        row = {"cpu_count": n}
        for name, (metric, factor) in SERIES.items():
            values = [runs[n, seed][metric] * factor for seed in SEEDS]
            for stat in (mean, min, max):
                row[f"{name}_{stat.__name__}"] = stat(values)
        # Compare values paired within the same run before aggregating gaps.
        gaps = [runs[n, seed]["measured_amat_cycles"] - runs[n, seed]["formula_amat_cycles"]
                for seed in SEEDS]
        for stat in (mean, min, max):
            row[f"amat_gap_{stat.__name__}"] = stat(gaps)
        summary.append(row)
    return summary


def draw(summary):
    fig, axes = plt.subplots(2, 2, figsize=(10, 7), layout="constrained")
    fig.suptitle("CPU-count sweep with one DMA engine", fontsize=16, fontweight="bold")
    panels = (
        ("A1  Total throughput", "Transactions per 1,000 cycles", ("throughput",)),
        ("A1  Bus utilisation", "Busy time (%)", ("utilisation_pct",)),
        ("A1  Achieved bandwidth", "Bytes per cycle", ("bandwidth",)),
        ("A3  CPU average memory access time", "Cycles per access", ("measured_amat", "formula_amat")),
    )
    styles = {
        "measured_amat": ("Measured", "#09667a", "o", "-"),
        "formula_amat": ("Formula", "#894619", "s", "--"),
    }
    for ax, (title, ylabel, names) in zip(axes.flat, panels):
        for name in names:
            label, colour, marker, line = styles.get(name, (None, "#09667a", "o", "-"))
            averages = [row[f"{name}_mean"] for row in summary]
            lows = [avg - row[f"{name}_min"] for avg, row in zip(averages, summary)]
            highs = [row[f"{name}_max"] - avg for avg, row in zip(averages, summary)]
            ax.errorbar(list(CPU_COUNTS), averages, yerr=[lows, highs],
                        color=colour, marker=marker, linestyle=line, capsize=3, label=label)
        ax.set(title=title, xlabel="CPU count", ylabel=ylabel, xticks=list(CPU_COUNTS))
        ax.grid(axis="y", alpha=0.25)
        ax.spines[["top", "right"]].set_visible(False)
        ax.set_ylim(bottom=0)
        if names[0] == "utilisation_pct":
            ax.set_ylim(0, 105)
        if names[0] == "bandwidth":
            ax.axhline(8, color="#666666", linestyle=":", label="8 B/cycle peak")
            ax.axhline(4, color="#894619", linestyle="--", label="4 B/cycle nominal limit")
            ax.set_ylim(0, 8.6)
        if names[0] in ("bandwidth", "measured_amat"):
            ax.legend(loc="best", frameon=False, fontsize=9)
    fig.supxlabel("Priority arbitration · Queue depth 8 · Seeds 0, 1, 2 · Mean and min–max range",
                  fontsize=10, color="#374151")
    fig.savefig(HERE / "sweep.pdf")
    fig.savefig(HERE / "sweep.png", dpi=180)
    plt.close(fig)


def main():
    runs = {key: validate(key, metrics) for key, metrics in read_runs().items()}
    summary = aggregate(runs)
    with (HERE / "summary.csv").open("w", newline="") as dest:
        writer = csv.DictWriter(dest, fieldnames=list(summary[0]))
        writer.writeheader()
        writer.writerows(summary)
    draw(summary)
    print(f"Verified {len(runs)} runs and rendered {len(summary)} CPU-count points.")


if __name__ == "__main__":
    main()
