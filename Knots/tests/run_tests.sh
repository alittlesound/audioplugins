#!/bin/bash
# Knots engine tests, without a DAW. Run from anywhere:  tests/run_tests.sh [extra compiler flags]
#   e.g.  tests/run_tests.sh -fsanitize=address,undefined -g
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-build-tests}; mkdir -p "$OUT"
CXX=${CXX:-c++}
# The MPC build's flags that matter to the sound: no fused multiply-add (the tables computed at start-up match the
# module's), wrapping integer overflow, no strict aliasing.
FLAGS="-O2 -std=gnu++14 -fwrapv -ffp-contract=off -fno-strict-aliasing -DTEST -Iengine -Iengine/mpc -w $*"
DSP="engine/braids/analog_oscillator.cc engine/braids/digital_oscillator.cc engine/braids/macro_oscillator.cc
     engine/braids/quantizer.cc engine/braids/resources.cc engine/stmlib/utils/random.cc"
LIBS=""
for f in $DSP; do o="$OUT/$(basename "${f%.cc}").o"; $CXX $FLAGS -c "$f" -o "$o"; LIBS="$LIBS $o"; done
$CXX $FLAGS -c engine/knots_engine.cc -o "$OUT/knots_engine.o"
$CXX $FLAGS -Dmpc_engine=mpc_engine_ref -Dmpc_engine_changed=mpc_engine_changed_ref -c tests/reference/knots_engine_mpc.cc -o "$OUT/knots_engine_mpc.o"
for t in compare_mpc engine_test; do
  $CXX $FLAGS tests/$t.cc $OUT/knots_engine.o $OUT/knots_engine_mpc.o $LIBS -lm -o "$OUT/$t"
  "$OUT/$t"
done
