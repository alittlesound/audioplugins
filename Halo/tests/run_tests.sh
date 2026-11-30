#!/bin/bash
# Halo engine tests, without a DAW. Run from anywhere:  tests/run_tests.sh [extra compiler flags]
#   e.g.  tests/run_tests.sh -fsanitize=address,undefined -g
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-build-tests}; mkdir -p "$OUT"
CXX=${CXX:-c++}
FLAGS="-O2 -std=gnu++14 -DTEST -Iengine -Iengine/mpc -Isrc -w $*"
DSP="engine/rings/dsp/part.cc engine/rings/dsp/resonator.cc engine/rings/dsp/string.cc engine/rings/dsp/fm_voice.cc
     engine/rings/resources.cc engine/stmlib/dsp/units.cc engine/stmlib/utils/random.cc"
LIBS=""
for f in $DSP; do o="$OUT/$(basename "${f%.cc}").o"; $CXX $FLAGS -c "$f" -o "$o"; LIBS="$LIBS $o"; done
$CXX $FLAGS -c engine/halo_engine.cc -o "$OUT/halo_engine.o"
$CXX $FLAGS -Dmpc_engine=mpc_engine_ref -c tests/reference/halo_engine_mpc.cc -o "$OUT/halo_engine_mpc.o"
for t in compare_mpc engine_test; do
  $CXX $FLAGS tests/$t.cc $OUT/halo_engine.o $OUT/halo_engine_mpc.o $LIBS -lm -o "$OUT/$t"
  "$OUT/$t"
done
