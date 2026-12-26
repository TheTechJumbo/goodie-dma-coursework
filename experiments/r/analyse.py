"""Recalculate the R experiment from the saved simulator output and burst samples."""

import csv
import math
import sys
from collections import defaultdict
from pathlib import Path
from statistics import mean

SEEDS = (0, 1, 2)
TARGET = 40
MARGIN = 2
SCALE = 1250
BASELINE = 100


def require(ok, message):
    if not ok:
        raise ValueError(message)


def key(row):
    return int(row["cycle_us"]), row["policy"], int(row["queue_depth"]), int(row["seed"])


def p95(values):
    return sorted(values)[math.ceil(0.95 * len(values)) - 1]


def read_data(directory):
    runs = defaultdict(dict)
    samples = defaultdict(list)
    with (directory / "raw.csv").open(newline="") as source:
        for row in csv.DictReader(source):
            run = key(row)
            settings = tuple(int(row[field]) for field in (
                "cpu_count", "dma_count", "timeout_seconds", "bus_width_bytes",
                "segment_0_wait", "segment_1_wait"))
            require(settings == (6, 1, 20, 8, 6, 6), f"Unexpected settings for {run}")
            field = row["scope"], row["metric"]
            value = float(row["value"])
            require(math.isfinite(value) and field not in runs[run], f"Invalid {field} for {run}")
            runs[run][field] = value
    with (directory / "samples.csv").open(newline="") as source:
        for row in csv.DictReader(source):
            run = key(row)
            samples[run].append(int(row["latency_ns"]) / (1000 * run[0]))
    require(samples.keys() == {r for r in runs if r[0] == SCALE}, "Missing or extra burst sets")
    groups = configurations(runs)
    for run, metrics in runs.items():
        validate(run, metrics, samples.get(run))
    for us, policy, depth in groups:
        if us == SCALE and policy == "priority":
            worst = max(runs[us, policy, depth, seed]["DMA latency", "p95_cycles"] for seed in SEEDS)
            if worst <= TARGET - MARGIN or depth == 13:
                require(depth == groups[-1][2], "Unexpected sweep endpoint")
                break
    else:
        raise ValueError("Sweep ended before a qualifying depth or the capacity bound")
    return runs, samples


def validate(run, metrics, samples):
    scale, _, depth, _ = run
    warmup = min(10000, 10000000 // scale)
    total = {k: v for (owner, k), v in metrics.items() if owner == "Overall"}
    require(total["warmup_cycles"] == warmup and total["measured_cycles"] == 20000000 // scale - warmup,
            f"Incorrect window for {run}")
    require(total["integrity_failures"] == 0 and total["max_queue_depth"] <= depth,
            f"Integrity or queue depth error for {run}")
    count = metrics["DMA latency", "samples"]
    require(count == total["dma_reads"] + total["dma_writes"] == metrics["DMA0", "completed"] > 0,
            f"DMA count mismatch for {run}")
    require(total["mean_nominal_service_cycles"] == 16, f"Incorrect service for {run}")
    require(all(metrics[f"CPU{i}", "fills"] > 0 for i in range(6)), f"CPU without fills for {run}")
    require(metrics["DMA0", "mean_queueing_cycles"] >= metrics["DMA0", "mean_residence_cycles"],
            f"Negative admission delay for {run}")
    if scale == SCALE:
        require(len(samples) == count and min(samples) >= 16, f"Bad burst samples for {run}")
        for name, stat in (("mean_cycles", mean), ("p95_cycles", p95), ("max_cycles", max)):
            require(math.isclose(stat(samples), metrics["DMA latency", name], rel_tol=1e-10),
                    f"Incorrect {name} for {run}")


def configurations(runs):
    depths = sorted({q for us, policy, q, seed in runs if us == SCALE and policy == "priority"})
    require(depths and depths == list(range(1, max(depths) + 1)) and max(depths) <= 13,
            "Incomplete priority sweep")
    controls = sorted({13, max(depths), max(depths) - 1} - {0})
    groups = [(BASELINE, "priority", q) for q in controls]
    groups += [(SCALE, "priority", q) for q in depths]
    groups += [(SCALE, p, max(depths)) for p in ("fifo", "rr")]
    require(runs.keys() == {(*g, seed) for g in groups for seed in SEEDS}, "Wrong run matrix")
    return groups


def report(runs, samples):
    groups = configurations(runs)
    lines = [
        "# R measurements", "",
        "All latencies are in bus cycles. Headroom is 40 minus the largest seed p95.",
        "A pass requires at least two cycles of headroom. The last two columns use",
        "individual bursts pooled across seeds. The default build saved summary statistics only.",
        "",
        "| µs/cycle | Policy | Slots | p95 seed 0 | p95 seed 1 | p95 seed 2 | Headroom | Pass | Pooled p95 | Within 40 |",
        "| ---: | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |",
    ]
    waits = []
    for group in groups:
        us, policy, depth = group
        keys = [(*group, seed) for seed in SEEDS]
        tails = [runs[k]["DMA latency", "p95_cycles"] for k in keys]
        headroom = TARGET - max(tails)
        passed = "yes" if headroom >= MARGIN else "no"
        cells = " | ".join(f"{v:.2f}" for v in tails)
        bursts = [value for k in keys for value in samples.get(k, [])]
        pool = "— | —"
        if bursts:
            hits = sum(t <= TARGET for t in bursts)
            pool = f"{p95(bursts):.2f} | {hits}/{len(bursts)} ({100 * hits / len(bursts):.1f}%)"
        label = f"| {us} | {policy} | {depth} |"
        lines.append(f"{label} {cells} | {headroom:+.2f} | {passed} | {pool} |")

        queue = mean(runs[k]["DMA0", "mean_queueing_cycles"] for k in keys)
        residence = mean(runs[k]["DMA0", "mean_residence_cycles"] for k in keys)
        latency = mean(runs[k]["DMA latency", "mean_cycles"] for k in keys)
        counts = ", ".join(str(int(runs[k]["DMA latency", "samples"])) for k in keys)
        waits.append(f"{label} {counts} | {queue - residence:.2f} | {residence:.2f} | "
                     f"{latency - queue:.2f} | {latency:.2f} |")

    lines += [
        "", "## DMA latency components", "",
        "These are unweighted means of the three seed means. Admission starts at",
        "the attempt to submit. Residence ends at grant. Service ends at completion.",
        "Components may differ from the total by rounding.", "",
        "| µs/cycle | Policy | Slots | Bursts by seed | Admission | Residence | Service | Total |",
        "| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: |",
        *waits,
    ]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    data, bursts = read_data(folder)
    (folder / "results.md").write_text(report(data, bursts), encoding="utf-8")
    print(f"Verified {len(data)} runs and {sum(map(len, bursts.values()))} individual DMA samples.")
