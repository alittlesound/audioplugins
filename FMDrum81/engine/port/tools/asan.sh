#!/bin/sh
# ASan + UBSan build of the engine and the fuzz test (gcc; __fp16 mapped to _Float16)
set -e; cd "$(dirname "$0")/../.."
O=/tmp/fmdasan; rm -rf $O; mkdir -p $O/obj
F="-std=gnu11 -DFMD_DESKTOP -D__fp16=_Float16 -O1 -g -w -fsanitize=address,undefined -fno-sanitize=bounds,alignment,shift,signed-integer-overflow,float-cast-overflow -fno-omit-frame-pointer -Iport/include -Ifirmware/Inc"
for f in $(cat port/sources.txt) port/src/*.c; do gcc $F -c $f -o $O/obj/$(echo $f | tr / _ | sed 's/\.c$/.o/'); done
for t in test/*.c; do gcc $F $t $O/obj/*.o -lm -o $O/$(basename $t .c); done
