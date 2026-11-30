#!/bin/sh
# Builds the engine as a static library plus the render test (host compiler).
set -e
cd "$(dirname "$0")/.."
CC=${CC:-clang}
OUT=${OUT:-/tmp/fmdbuild}
mkdir -p $OUT/obj
CFLAGS="-std=gnu11 -DFMD_DESKTOP -O2 -w -fno-strict-aliasing -ffp-contract=off -Iport/include -Ifirmware/Inc"
for f in $(cat port/sources.txt) port/src/*.c; do $CC $CFLAGS -c $f -o $OUT/obj/$(echo $f | tr / _ | sed 's/\.c$/.o/'); done
ar rcs $OUT/libfmdengine.a $OUT/obj/*.o
for t in test/*.c; do $CC $CFLAGS $t $OUT/libfmdengine.a -lm -o $OUT/$(basename $t .c); done
echo built $OUT/libfmdengine.a
