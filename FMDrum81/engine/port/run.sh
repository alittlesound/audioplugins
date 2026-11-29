#!/bin/sh
# compile all engine sources, print first errors
cd "$(dirname "$0")/.."
CC=${CC:-clang}
mkdir -p /tmp/o
for f in $(cat port/sources.txt); do $CC -std=gnu11 -DFMD_DESKTOP -O1 -c -w -Iport/include -Ifirmware/Inc $f -o /tmp/o/$(basename $f .c).o 2>&1 | grep -m3 error | sed "s|^|$(basename $f): |"; done
