#!/bin/zsh
# Reruns every gen-book measurement back to back, so all tables come from one session.
# Usage (from the repo root, after building book_bench):  zsh tools/run_all.sh > results.txt
F=data/bx_clean.itch

echo "== store comparison (W = 65536 for the nursery stores) =="
for s in std Boost Dense; do
    echo "-- $s"; ./book_bench $F $s | grep -E "checksum|median_time|ns_per_book_msg"
done
for s in nursery nursery_flat; do
    echo "-- $s 65536"; ./book_bench $F $s 65536 | grep -E "checksum|median_time|ns_per_book_msg"
done

echo "== W sweep, nursery_flat =="
for w in 1024 4096 16384 65536 262144; do
    echo "-- W=$w"; ./book_bench $F nursery_flat $w | grep -E "checksum|ns_per_book_msg"
done

echo "== latency (batches of 1024 book messages) =="
./book_bench $F latency nursery_flat 65536
./book_bench $F latency Dense
