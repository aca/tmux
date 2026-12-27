#!/bin/sh
set -e

# Compare with plain.sh to measure the cost of 63 idle background windows.
BENCH_IDLE_WINDOWS=63
. "$(dirname "$0")/plain.sh"
