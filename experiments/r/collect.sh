#!/bin/sh
# Run from the project root. Write measurements into a fresh temporary directory.
set -eu
dir=$(mktemp -d)
echo "Results directory $dir"
mkdir "$dir/runs"
cp -r codebase "$dir/default"
make -s -C "$dir/default" clean
make -s -C "$dir/default" -j4 CC=gcc-13 CFLAGS='-std=c11 -O2 -Werror -pedantic'
gcc-13 -std=c11 -O2 -Werror -pedantic -Wall -Wextra -pthread \
  -DCYCLE_MICROSECONDS=1250 -Icodebase -Wl,--wrap=metrics_summarize \
  experiments/r/samples.c codebase/*.c -o "$dir/scaled"
cd "$dir"
for seed in 0 1 2; do
    timeout 30 default/dma-sim -C -n 6 -D 1 -p priority -q 13 -t 20 -S "$seed" \
        > "runs/100-priority-13-$seed.csv" 2> status
done
measure_depth() {
    for seed in 0 1 2; do
        stem="runs/1250-$1-$2-$seed"
        timeout 30 ./scaled -C -n 6 -D 1 -p "$1" -q "$2" -t 20 -S "$seed" \
            > "$stem.csv" 2> status
        mv dma_ns.txt "$stem.ns"
        awk -F, '$11=="DMA latency" && $12=="p95_cycles" {print FILENAME, $13}' "$stem.csv"
    done
}
for depth in $(seq 1 13); do
    measure_depth priority "$depth"
    if awk -F, '$11=="DMA latency" && $12=="p95_cycles" && $13<=38 {passed++}
                END {exit (passed!=3)}' runs/1250-priority-"$depth"-*.csv; then
        break
    fi
done
for policy in fifo rr; do
    measure_depth "$policy" "$depth"
done
for q in "$((depth - 1))" "$depth"; do
    if [ "$q" -lt 1 ] || [ "$q" -eq 13 ]; then continue; fi
    for seed in 0 1 2; do
        path="runs/100-priority-$q-$seed.csv"
        timeout 30 default/dma-sim -C -n 6 -D 1 -p priority -q "$q" -t 20 -S "$seed" \
            > "$path" 2> status
        awk -F, '$11=="DMA latency" && $12=="p95_cycles" {print FILENAME, $13}' "$path"
    done
done
awk 'FNR > 1 || NR == 1' runs/*.csv > raw.csv
awk 'BEGIN {print "cycle_us,policy,queue_depth,seed,latency_ns"}
     FNR == 1 {split(FILENAME, a, /[\/.-]/)}
     {print a[2] "," a[3] "," a[4] "," a[5] "," $1}' runs/*.ns > samples.csv
