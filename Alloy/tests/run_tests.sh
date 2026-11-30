#!/bin/bash
# Alloy engine tests, without a DAW. Run from anywhere:  tests/run_tests.sh [extra compiler flags]
#   e.g.  tests/run_tests.sh -fsanitize=address,undefined -g
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-build-tests}; mkdir -p "$OUT"
CXX=${CXX:-c++}
FLAGS="-O2 -std=gnu++14 -DTEST -Iengine -Iengine/mpc -w $*"
E=engine/elements
DSP="$E/dsp/part.cc $E/dsp/voice.cc $E/dsp/exciter.cc $E/dsp/multistage_envelope.cc $E/dsp/ominous_voice.cc
     $E/dsp/resonator.cc $E/dsp/string.cc $E/dsp/tube.cc $E/resources.cc engine/stmlib/dsp/units.cc
     engine/stmlib/utils/random.cc"
LIBS=""
for f in $DSP; do o="$OUT/$(basename "${f%.cc}").o"; $CXX $FLAGS -c "$f" -o "$o"; LIBS="$LIBS $o"; done
$CXX $FLAGS -c engine/alloy_engine.cc -o "$OUT/alloy_engine.o"
$CXX $FLAGS -Dmpc_engine=mpc_engine_ref -Dmpc_engine_changed=mpc_engine_changed_ref -c tests/reference/alloy_engine_mpc.cc -o "$OUT/alloy_engine_mpc.o"
for t in compare_mpc engine_test; do
  $CXX $FLAGS tests/$t.cc $OUT/alloy_engine.o $OUT/alloy_engine_mpc.o $LIBS -lm -o "$OUT/$t"
  "$OUT/$t"
done
