"""Check the A2 CSV and regenerate the comparison tables with Python 3."""

import csv
import math
from collections import defaultdict
from pathlib import Path
from statistics import mean

HERE = Path(__file__).resolve().parent
SEEDS = range(4)
POLICIES = ("fifo", "priority")
CPUS = [f"CPU{i}" for i in range(8)]
OWNERS = ["DMA0", *CPUS]
CONFIG = dict(cpu_count=8, dma_count=1, queue_depth=8, timeout_seconds=20,
              cycle_us=100, bus_width_bytes=8, segment_0_wait=6, segment_1_wait=6)


def check(condition, message):
    if not condition:
        raise ValueError(message)


def validate(key, run):
    total = run["Overall"]
    check(total["warmup_cycles"] == 10000 and total["measured_cycles"] == 190000,
          f"{key}: incorrect measurement window")
    check(total["integrity_failures"] == 0, f"{key}: integrity failure")
    check(0.95 <= total["bus_utilisation_fraction"] <= 1, f"{key}: check saturation")
    check(total["mean_nominal_service_cycles"] == 16, f"{key}: service cost")
    for owner in OWNERS:
        m = run[owner]
        check(m["completed"] > 0, f"{key}: investigate lack of progress for {owner}")
        check(0 <= m["mean_residence_cycles"] <= m["mean_queueing_cycles"]
              <= m["max_queueing_cycles"], f"{key}: invalid queue times for {owner}")
        check(m["lifetime_admitted"] == m["lifetime_granted"] + m["lifetime_still_queued"]
              and m["lifetime_granted"] == m["lifetime_completed"],
              f"{key}: unaccounted requests for {owner}")
    for metric in ("completed", "fills", "write_backs", "dma_reads", "dma_writes",
                   "bus_utilisation_fraction"):
        check(math.isclose(sum(run[o][metric] for o in OWNERS), total[metric]),
              f"{key}: inconsistent {metric}")
    weighted_wait = sum(run[o]["mean_queueing_cycles"] * run[o]["completed"] for o in OWNERS)
    check(math.isclose(weighted_wait / total["completed"], total["mean_queueing_cycles"])
          and total["max_queueing_cycles"] == max(run[o]["max_queueing_cycles"] for o in OWNERS),
          f"{key}: inconsistent queueing totals")
    counts = {"CPU latency": total["fills"], "DMA latency": total["dma_reads"] + total["dma_writes"]}
    check(sum(counts.values()) + total["write_backs"] == total["completed"],
          f"{key}: incomplete traffic mix")
    for scope, count in counts.items():
        latency = run[scope]
        check(latency["samples"] == count > 0, f"{key}: {scope} count")
        for metric in ("mean_cycles", "p95_cycles"):
            check(16 <= latency[metric] <= latency["max_cycles"], f"{key}: {scope} {metric}")
    check(run["DMA latency"]["mean_cycles"] >= run["DMA0"]["mean_queueing_cycles"] + 16,
          f"{key}: missing DMA service time")


def read_runs():
    runs = {}
    with (HERE / "raw.csv").open(newline="") as source:
        for row in csv.DictReader(source):
            key = row["policy"], int(row["seed"])
            check(all(int(row[k]) == v for k, v in CONFIG.items()), f"{key}: configuration")
            run = runs.setdefault(key, defaultdict(dict))
            scope, name = row["scope"], row["metric"]
            value = float(row["value"])
            check(math.isfinite(value) and name not in run[scope], f"{key}: invalid {scope} {name}")
            run[scope][name] = value
    check(runs.keys() == {(p, s) for p in POLICIES for s in SEEDS}, "Incomplete or extra runs")
    for key, run in runs.items():
        validate(key, run)
    return runs


def span(values):
    return f"{mean(values):.2f} [{min(values):.2f}–{max(values):.2f}]"


def tables(runs):
    lines = [
        "# A2 measurements",
        "",
        "Times are in cycles. Each bracketed cell gives the mean of four run statistics",
        "followed by their minimum and maximum. The p95 is calculated within each run.",
        "The upper end of each maximum range is the largest observed value.",
        "",
        "## Latency by class",
        "",
        "| Policy | Traffic | Mean | p95 | Maximum |",
        "| --- | --- | ---: | ---: | ---: |",
    ]
    for scope in ("DMA latency", "CPU latency"):
        for policy in POLICIES:
            rows = [runs[policy, s][scope] for s in SEEDS]
            cells = [span([row[m] for row in rows]) for m in ("mean_cycles", "p95_cycles", "max_cycles")]
            lines.append(f"| {policy} | {scope.split()[0]} | " + " | ".join(cells) + " |")

    lines += [
        "", "## Queueing by initiator", "",
        "Each maximum covers the interval from first submission attempt to bus grant.",
        "CPU queueing includes both fills and posted write-backs.", "",
        "| Initiator | FIFO mean | Priority mean | FIFO maximum | Priority maximum |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for owner in OWNERS:
        cells = [span([runs[p, s][owner][m] for s in SEEDS])
                 for m in ("mean_queueing_cycles", "max_queueing_cycles") for p in POLICIES]
        lines.append(f"| {owner} | " + " | ".join(cells) + " |")

    lines += [
        "", "## Matched runs", "",
        "The last column gives the smallest completed fill count among the eight CPUs.",
        "Each row covers 190,000 measured cycles.", "",
        "| Seed | Policy | Busy (%) | DMA bursts | DMA p95 | CPU fills | CPU p95 | Fewest fills per CPU |",
        "| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for seed in SEEDS:
        for policy in POLICIES:
            run = runs[policy, seed]
            cpu, dma = run["CPU latency"], run["DMA latency"]
            busy = run["Overall"]["bus_utilisation_fraction"]
            fewest = min(run[o]["fills"] for o in CPUS)
            lines.append(f"| {seed} | {policy} | {100 * busy:.2f} | {dma['samples']:.0f} | "
                         f"{dma['p95_cycles']:.2f} | {cpu['samples']:.0f} | "
                         f"{cpu['p95_cycles']:.2f} | {fewest:.0f} |")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    data = read_runs()
    (HERE / "results.md").write_text(tables(data), encoding="utf-8")
    print(f"Checked {len(data)} runs and wrote results.md")
