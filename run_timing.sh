#!/bin/bash
# run_timing.sh
# Name: Jim Luzano-Belfield
# Assignment: Lab 12 - Multithreading
# Section: CPE-2600-<SECTION>
#
# Times mandelmovie (50 frames) for every combination of thread count
# and process count. Saves the results to timing.csv
# (threads,processes,seconds) and prints a Markdown table with threads
# down the side and processes across the top, ready to paste into README.md.
#
# Usage: ./run_timing.sh
# Custom lists:  THREADS="1 2 4" PROCS="1 2 4" ./run_timing.sh

THREADS=${THREADS:-1 2 5 10 20}
PROCS=${PROCS:-1 2 5 10 20}

make -s || exit 1
echo "threads,processes,seconds" > timing.csv
TIMEFORMAT=%R   # bash's built-in time prints only real (wall clock) seconds

for t in $THREADS; do
    for p in $PROCS; do
        rm -f mandel*.jpg
        secs=$( { time ./mandelmovie -p "$p" -t "$t" > /dev/null; } 2>&1 )
        echo "$t threads, $p processes: $secs s"
        echo "$t,$p,$secs" >> timing.csv
    done
done
echo "Results saved to timing.csv"
echo

# Markdown table: one row per thread count, one column per process count
printf "| Threads \\\\ Processes |"
for p in $PROCS; do printf " %s |" "$p"; done
printf "\n|---|"
for p in $PROCS; do printf "%s" "---|"; done
printf "\n"
for t in $THREADS; do
    printf "| **%s** |" "$t"
    for p in $PROCS; do
        secs=$(awk -F, -v t="$t" -v p="$p" '$1==t && $2==p {printf "%.1f", $3}' timing.csv)
        printf " %s |" "$secs"
    done
    printf "\n"
done
