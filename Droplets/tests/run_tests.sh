#!/bin/bash
# Droplets engine tests, without a DAW. Run from anywhere:  tests/run_tests.sh [extra compiler flags]
#   e.g.  tests/run_tests.sh -fsanitize=address,undefined -g
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-build-tests}; mkdir -p "$OUT"
CXX=${CXX:-c++}
FLAGS="-O2 -std=gnu++14 -ffp-contract=off -fwrapv -fno-strict-aliasing -DTEST -Iengine -Iengine/mpc -w $*"
B=engine/beads
DSP="$B/dsp/delay_clock.cc $B/dsp/delay_controller.cc $B/dsp/mu_law.cc $B/dsp/processor.cc $B/dsp/trigger_generator.cc
     $B/resources.cc engine/stmlib/dsp/units.cc engine/stmlib/utils/random.cc"
LIBS=""
for f in $DSP; do o="$OUT/$(basename "${f%.cc}").o"; $CXX $FLAGS -c "$f" -o "$o"; LIBS="$LIBS $o"; done
$CXX $FLAGS -c engine/droplets_engine.cc -o "$OUT/droplets_engine.o"
$CXX $FLAGS -Dmpc_engine=mpc_engine_ref -Dmpc_engine_changed=mpc_engine_changed_ref -c tests/reference/droplets_engine_mpc.cc -o "$OUT/droplets_engine_mpc.o"
for t in compare_mpc engine_test; do
  $CXX $FLAGS tests/$t.cc $OUT/droplets_engine.o $OUT/droplets_engine_mpc.o $LIBS -lm -o "$OUT/$t"
  "$OUT/$t"
done
