#!/bin/sh
# play.sh <first seed> <last seed>: plays hostile.py's levels on the bench (tools/bench/build.sh
# first), Mario running, jumping and going into doors; prints the seeds that end in a sanitizer's report
D=$(cd "$(dirname "$0")" && pwd)
export PROJ=$(cd "$D/../.." && pwd) NOAHEAD=1 ASAN_OPTIONS=detect_leaks=0
cd /tmp/sm63bench
for s in $(seq "$1" "$2"); do
	c=/tmp/hostile_$1.txt
	python3 "$D/hostile.py" "$s" > "$c"
	awk -v s="$s" -v shot="$c.ppm" 'BEGIN{srand(s); for(i=0;i<220;i++){r=rand(); print (r<.45?"R":r<.6?"L":"") (rand()<.15?"J":"") (rand()<.05?"X":"") (rand()<.05?"U":"") (rand()<.05?"D":"") (rand()<.05?"P":"") (rand()<.1?"F":"") (rand()<.1?"A":""); if(i%50==25) print "#" shot; if(i%70==69) print "@" int(rand()*900) " " 100+int(rand()*400)}}' |
		SEED=$s FLUDD=1 LDCODE=$c timeout 120 ./drv > "$c.out" 2> "$c.err"
	r=$?
	[ $r = 0 ] || { echo "seed $s: exit $r"; grep -m1 -E "ERROR|runtime error" "$c.err"; grep -m2 -E "#[0-4] .*source/" "$c.err"; }
done
