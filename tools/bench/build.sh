#!/bin/sh
# build.sh [repo] [outdir]: the game's code for a PC (gcc, libpng, freetype), with the bench's
# stand-ins for libctru and citro2d. Run <outdir>/drv from there (see gen.py):
#   ROOM=1-1 X=0 Y=0 NOTRAP=1 PROJ=<repo> ./drv < buttons.txt
set -e
B=$(cd "$(dirname "$0")" && pwd)
R=$(cd "${1:-$B/../..}" && pwd)
O=${2:-/tmp/sm63bench}
mkdir -p "$O/o"
ln -sfn "$R/romfs" "$O/romfs:"
F="-g -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=object-size -DFAKE_MAIN -include $B/fake/version.h -I$B -I$B/fake -I$R/source -I$R/include $(pkg-config --cflags freetype2)"
SRC=$(ls "$R"/source/*.c "$R"/source/qr/*.c | grep -v -E '/(main|music|sfx|movie|menu|pause|select|heap|sheetload|ldcam)\.c$')
python3 "$B/gen.py" "$R" "$O/drv.c"
for f in $SRC "$B/fakeimpl.c" "$B/shot.c" "$B/ldbench.c" "$O/drv.c"; do
	o="$O/o/$(basename "$f" .c).o"
	[ "$o" -nt "$f" ] && [ -z "$(find "$R/source" "$B" -name '*.h' -newer "$o" -print -quit)" ] || echo "$f $o"
done | xargs -P "$(nproc)" -L 1 sh -c "gcc $F -c \$0 -o \$1"
gcc -fsanitize=address,undefined -o "$O/drv" $(for f in $SRC; do echo "$O/o/$(basename "$f" .c).o"; done) "$O/o/fakeimpl.o" "$O/o/shot.o" "$O/o/ldbench.o" "$O/o/drv.o" -lpng -lfreetype -lm -lpthread
echo "$O/drv"

# the films' player, with every source but main.c and the sound
SRC=$(ls "$R"/source/*.c "$R"/source/qr/*.c | grep -v -E '/(main|music|sfx|heap|sheetload|ldcam)\.c$')
for f in "$R/source/movie.c" "$R/source/menu.c" "$R/source/pause.c" "$R/source/select.c" "$B/mov.c"; do
	gcc $F -DALL_SOURCES -c "$f" -o "$O/o/$(basename "$f" .c).o"
done
gcc $F -DALL_SOURCES -c "$B/fakeimpl.c" -o "$O/o/fakeall.o"
gcc -fsanitize=address,undefined -o "$O/mov" $(for f in $SRC; do echo "$O/o/$(basename "$f" .c).o"; done) "$O/o/fakeall.o" "$O/o/shot.o" "$O/o/mov.o" -lpng -lfreetype -lm -lpthread
echo "$O/mov"

# the menus alone, driven from standard input (menubench.c)
gcc $F -DALL_SOURCES -c "$B/menubench.c" -o "$O/o/menubench.o"
gcc -fsanitize=address,undefined -o "$O/men" $(for f in $SRC; do echo "$O/o/$(basename "$f" .c).o"; done) "$O/o/fakeall.o" "$O/o/shot.o" "$O/o/menubench.o" -lpng -lfreetype -lm -lpthread
echo "$O/men"

# the Level Designer alone (edbench.c)
gcc $F -DALL_SOURCES -c "$B/edbench.c" -o "$O/o/edbench.o"
gcc -fsanitize=address,undefined -o "$O/ed" $(for f in $SRC; do echo "$O/o/$(basename "$f" .c).o"; done) "$O/o/fakeall.o" "$O/o/shot.o" "$O/o/edbench.o" -lpng -lfreetype -lm -lpthread
echo "$O/ed"
