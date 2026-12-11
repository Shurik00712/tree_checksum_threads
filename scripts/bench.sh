set -e

ROOT=data/bench_tree
OUT=data/bench_output
rm -rf "$ROOT" "$OUT"
mkdir -p "$ROOT"
dd if=/dev/zero of="$ROOT/file1.bin" bs=1M count=32 >/dev/null 2>&1
dd if=/dev/zero of="$ROOT/file2.bin" bs=1M count=32 >/dev/null 2>&1

printf "threads,time_ms,mb_per_s,speedup\n" | tee scripts/bench_results.txt
BASE=""
for threads in 1 2 4 8
do
    START=$(date +%s%3N)
    ./build/tree_checksum --root "$ROOT" --output-dir "$OUT" --threads "$threads" --block-size 1048576 >> /dev/null
    END=$(date +%s%3N)
    TIME=$((END-START))
    if [ -z "$BASE" ]
    then
        BASE=$TIME
    fi
    SPEED=$(awk -v base="$BASE" -v time="$TIME" 'BEGIN { printf "%.2f", base/time }')
    MBPS=$(awk -v time="$TIME" 'BEGIN { printf "%.2f", 64.0/(time/1000.0) }')
    printf "%s,%s,%.2f,%s\n" "$threads" "$TIME" "$MBPS" "$SPEED" | tee -a scripts/bench_results.txt
done
