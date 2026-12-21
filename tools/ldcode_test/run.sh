#!/bin/sh
# Tests of source/ldcode.c on a PC: round trip of random codes written the way
# the original writes them (as_ref.py), then random edits of those codes under
# AddressSanitizer and UBSan. ./run.sh [fuzz iterations]
set -e
D=$(cd "$(dirname "$0")" && pwd); S=$D/../../source; T=$(mktemp -d)
gcc -g -O1 -Wall -fsanitize=address,undefined -I$S -o $T/t $D/t.c $S/ldcode.c
gcc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -I$S -o $T/fz $D/fuzz.c $D/fuzzmain.c $S/ldcode.c
for s in $(seq 1 200); do python3 $D/as_ref.py $s > $T/c; $T/t < $T/c > /dev/null || { echo "seed $s failed"; exit 1; }; done
echo "200 round trips ok"
for s in 1 2 3 4 5; do python3 $D/as_ref.py $s | head -1 > $T/s$s 2>/dev/null || true; done
$T/fz ${1:-1000000} $T/s1 $T/s2 $T/s3 $T/s4 $T/s5
