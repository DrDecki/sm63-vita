#!/bin/sh
set -e
cd "$(dirname "$0")"
: "${VITASDK:=/usr/local/vitasdk}"
export VITASDK
mkdir -p build-vita
if [ ! -f build-vita/sm63.pak ] || [ "$1" = assets ]; then
	[ -d build-vita/hires ] && HIRES="--hires build-vita/hires"
	python3 vita/tools/build_assets.py build-vita/sm63.pak $HIRES
fi
cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" > /dev/null
cmake --build build-vita -j"$(nproc)"
