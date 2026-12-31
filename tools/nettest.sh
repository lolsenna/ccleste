#!/bin/sh
# usage: tools/nettest.sh <GekkoNet source dir> <GekkoNet static lib> [frames] [loss %] [latency ms] [jitter ms]
set -e
G=$1; LIB=$2; N=${3:-600}; LOSS=${4:-0}; LAT=${5:-0}; JIT=${6:-0}
cd "$(dirname "$0")/.."
gcc -O1 -w -I. -I"$G/GekkoLib/include" -DCELESTE_TEST_HOOKS -DTILEMAP_FILE='"tilemap.h"' tools/nettest.c "$LIB" -lstdc++ -lm -o /tmp/nettest
P1=$((20000 + $$ % 20000)); P2=$((P1 + 1))
/tmp/nettest 1 $P1 $P2 $N $LOSS $LAT $JIT /tmp/nettest1.log &
/tmp/nettest 2 $P2 $P1 $N $LOSS $LAT $JIT /tmp/nettest2.log &
wait
if cmp -s /tmp/nettest1.log /tmp/nettest2.log; then echo "MATCH: both players had the same game state on all $N frames"; else echo "MISMATCH"; diff /tmp/nettest1.log /tmp/nettest2.log | head -5; exit 1; fi
