#!/bin/sh
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
gcc -g -O2 -Wall -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$R/source" -I"$R/tools/ldcode_test" -I"$R/source/qr" -o /tmp/ldshare_test \
	"$R/tools/ldshare_test/t.c" "$R/source/ldshare.c" "$R/source/ldcode.c" "$R"/source/qr/*.c -lm
/tmp/ldshare_test "$@"
