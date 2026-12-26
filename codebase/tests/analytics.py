"""Run the brief §4.3 checks against a default build. Python 3, standard library."""
from collections import Counter, defaultdict
import csv
import math
import statistics
import subprocess
import sys


SECONDS = 5
SEEDS = (0, 1, 2)
START, END = 10_000, SECONDS * 10_000  # 100 us per cycle
T = END - START
SERVICE = 1 + 1 + 6 + math.ceil(64 / 8)  # §2.5, same for both segments
# Each endpoint in the trace rounds to the nearest 0.001 cycle.
EPS = 0.0010001


def check(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {message}")


def close(name, actual, expected, tolerance=1e-9):
    check(abs(actual - expected) <= tolerance,
          f"{name} = {actual:g}, expected {expected:g} ± {tolerance:g}")


def compare(name, actual, prediction):
    check(prediction > 0, f"{name} has no positive reference")
    error = actual - prediction
    print(f"  {name:<12} {actual:10.6f} vs {prediction:10.6f}"
          f"  abs={abs(error):.6f}  rel={error / prediction:+.2%}")
    return actual


def replay(trace, policy):
    """Rebuild intervals from events. An abandoned request occupies a slot to stop."""
    requests = {}
    pending = {}
    decisions = 0
    for line in trace.splitlines():
        if not line.startswith("trace "):
            continue
        fields = dict(item.split("=") for item in line.split()[1:])
        key = fields["initiator"], int(fields["attempt"])
        event = fields["event"]
        if event == "attempt":
            requests[key] = {"kind": fields["kind"]}
        request = requests[key]
        check(event not in request, f"duplicate {event} for {key}")
        request[event] = float(fields["cycle"])
        if event == "admit":
            pending[key] = None  # insertion order is admission order
        if event == "grant":
            oldest = next(iter(pending))
            high = next((k for k in pending if k[0].startswith("DMA")), oldest)
            decisions += high != oldest
            expected = high if policy == "priority" else oldest
            check(key == expected, f"{policy} granted {key}, expected {expected}")
            del pending[key]
        if event == "complete":
            check(request["complete"] - request["grant"] >= SERVICE - EPS,
                  f"{key} completed in less than {SERVICE} cycles")
    for key, request in requests.items():
        check(("grant" in request) == ("complete" in request), f"unpaired grant {key}")
        check(("admit" in request) == ("grant" in request or "abandon" in request),
              f"unaccounted admission {key}")
    return requests, decisions


def overlap(start, end):
    return max(0, min(end, END) - max(start, START))


def validate(output, trace, n, dma, policy):
    metrics = defaultdict(dict)
    for row in csv.DictReader(output.splitlines()):
        config = tuple(int(row[k]) for k in ("cycle_us", "bus_width_bytes",
                                             "segment_0_wait", "segment_1_wait"))
        check(config == (100, 8, 6, 6), "requires default timing and bus parameters")
        metrics[row["scope"]][row["metric"]] = float(row["value"])
    total = metrics["Overall"]
    close("warm-up", total["warmup_cycles"], START)
    close("window", total["measured_cycles"], T)
    close("integrity failures", total["integrity_failures"], 0)
    requests, decisions = replay(trace, policy)
    if dma:
        check(decisions > 0, "no grant distinguished FIFO from priority")

    # Events rounded precisely to a boundary could fall on either side.
    # The bus is serial, so there can be at most one such completion per edge.
    completed = sorted((r["complete"], key) for key, r in requests.items()
                       if "complete" in r and START <= r["complete"] <= END)
    count = total["completed"]
    for edge in (END, START):
        if len(completed) > count:
            completed = [(t, k) for t, k in completed if t != edge]
    check(len(completed) == count > 0, "completion count disagrees with trace")
    cohort = [requests[key] for _, key in completed]
    by_owner = Counter(key[0] for _, key in completed)
    owners = [f"CPU{i}" for i in range(n)] + [f"DMA{i}" for i in range(dma)]
    nominal = 0
    for owner in owners:
        m = metrics[owner]
        close(f"{owner} completions", m["completed"], by_owner[owner])
        close(f"{owner} rate", m["transactions_per_1000_cycles"], 1000 * by_owner[owner] / T)
        close(f"{owner} admissions", m["lifetime_admitted"],
              m["lifetime_granted"] + m["lifetime_still_queued"])
        close(f"{owner} grants", m["lifetime_granted"], m["lifetime_completed"])
        nominal += m["transactions_per_1000_cycles"] / 1000 * SERVICE

    x = total["transactions_per_1000_cycles"] / 1000
    close("throughput", x, count / T)
    close("nominal service", total["mean_nominal_service_cycles"], SERVICE)
    residence = total["mean_residence_cycles"]
    depth = compare("L vs X*R", total["mean_queue_depth"], x * residence)
    busy = compare("U vs sum XiS", total["bus_utilisation_fraction"], nominal)

    # Reconstruct the finite-window corrections independently. Only completed
    # requests enter X and R, but the two integrals clip *all* intervals.
    admitted = [r for r in requests.values() if "admit" in r]
    granted = [r for r in requests.values() if "grant" in r]
    queue_area = sum(overlap(r["admit"], r.get("grant", END)) for r in admitted)
    busy_area = sum(overlap(r["grant"], r["complete"]) for r in granted)
    waits = sum(r["grant"] - r["admit"] for r in cohort)
    service = sum(r["complete"] - r["grant"] for r in cohort)
    print(f"  X={1000*x:.3f}/1000 R={residence:.4f} service={service/count:.4f}"
          f" excess={service/count - SERVICE:+.4f} cycles"
          f"  edges L={(queue_area-waits)/T:+.6f} U={(busy_area-service)/T:+.6f}"
          f"  distinguishing grants={decisions}")
    close("mean residence", residence, waits / count, EPS)
    close("Little's law residual", depth - x * residence,
          (queue_area - waits) / T, EPS * (len(admitted) + count) / T)
    # A systematically too-long service must not be excused as scheduling
    # noise. Require at least one transfer within the brief C.6's two cycles.
    check(min(r["complete"] - r["grant"] for r in cohort) <= SERVICE + 2 + EPS,
          "no transfer within two cycles of nominal service, check clock or service cost")
    overshoot = service - count * SERVICE
    close("utilisation law residual", busy - nominal,
          (overshoot + busy_area - service) / T, EPS * len(granted) / T)

    if dma:
        return x * 1000, depth, busy

    fills = [(key, requests[key]) for _, key in completed if requests[key]["kind"] == "fill"]
    accesses = total["accesses"]
    check(accesses >= len(fills) > 0, "missing CPU accesses or fills")
    # In a single CPU stream a dirty victim is posted immediately before its fill.
    dirty = sum(requests.get((owner, attempt - 1), {}).get("kind") == "write-back"
                for (owner, attempt), _ in fills)
    check(0 < dirty < len(fills), "need both clean and dirty misses")
    miss_rate, d = len(fills) / accesses, dirty / len(fills)
    close("miss count", total["misses"], len(fills))
    close("dirty victims", total["dirty_victims"], dirty)
    close("miss rate", total["miss_rate"], miss_rate)
    close("dirty fraction", total["dirty_victim_fraction"], d)
    formula = 1 + miss_rate * (SERVICE + 1 + d * SERVICE)
    close("formula AMAT", total["formula_amat_cycles"], formula)
    amat = compare("AMAT", total["measured_amat_cycles"], formula)
    latency = sum(r["complete"] - r["attempt"] for _, r in fills)
    extra = latency - (len(fills) + dirty) * SERVICE
    close("AMAT residual", amat - formula, extra / accesses, EPS * miss_rate)
    rate = compare("CPU/1000", 1000 * accesses / T, 1000 / (3 + amat))
    # Compute is uniform on 1..5 (variance 2). Allow six standard errors
    # below its mean, plus one full miss straddling the left boundary.
    slack = 6 * math.sqrt(2 / accesses) + (max(
        r["complete"] - r["attempt"] for _, r in fills) + 7) / accesses
    check(T / accesses >= 3 + amat - slack, "CPU exceeds compute and access budget")
    print(f"  accesses={accesses:g} misses={len(fills)} dirty={dirty} m={miss_rate:.5f}"
          f" d={d:.5f} extra CPU cycles/access={T/accesses - 3 - amat:+.4f}")
    return x * 1000, depth, busy, amat, rate


def main(executable):
    print(f"Measured vs predicted, signed relative error. Window [{START},{END}) cycles,"
          f" service={SERVICE} cycles. Trace enabled, including its timing overhead.")
    for n, dma, q, policy in [(1, 0, 8, "fifo"), (8, 2, 2, "fifo"), (8, 2, 2, "priority")]:
        runs = []
        for seed in SEEDS:
            args = f"-n {n} -D {dma} -q {q} -p {policy} -t {SECONDS} -S {seed} -C -v"
            print(f"$ {executable} {args}", flush=True)
            proc = subprocess.run([executable, *args.split()], capture_output=True,
                                  text=True, timeout=SECONDS + 5)
            check(proc.returncode == 0, f"exit {proc.returncode}\n{proc.stderr[-1000:]}")
            runs.append(validate(proc.stdout, proc.stderr, n, dma, policy))
        print("PASS all seeds, zero integrity failures. Mean [min, max]")
        for name, values in zip(("X/1000 cycles", "L", "U", "AMAT", "CPU/1000"), zip(*runs)):
            print(f"  {name:<14} {statistics.mean(values):.6f}"
                  f" [{min(values):.6f}, {max(values):.6f}]")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "./dma-sim")
