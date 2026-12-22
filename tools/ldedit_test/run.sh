#!/bin/sh
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
gcc -g -O1 -Wall -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$R/source" -I"$R/tools/ldcode_test" -o /tmp/ldedit_test \
	"$R/tools/ldedit_test/t.c" "$R/source/ldedit.c" "$R/source/ldcode.c" -lm
/tmp/ldedit_test "$@"
