#!/bin/bash
# Mist engine tests, without a DAW. Run from anywhere:  tests/run_tests.sh [extra compiler flags]
#   e.g.  tests/run_tests.sh -fsanitize=address,undefined -g
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-build-tests}; mkdir -p "$OUT"
CXX=${CXX:-c++}
FLAGS="-O2 -std=gnu++14 -DTEST -Iengine -Iengine/mpc -w $*"
C=engine/clouds
DSP="$C/dsp/correlator.cc $C/dsp/granular_processor.cc $C/dsp/mu_law.cc $C/dsp/pvoc/frame_transformation.cc
     $C/dsp/pvoc/phase_vocoder.cc $C/dsp/pvoc/stft.cc $C/resources.cc engine/stmlib/dsp/units.cc
     engine/stmlib/dsp/atan.cc engine/stmlib/utils/random.cc"
LIBS=""
for f in $DSP; do o="$OUT/$(basename "${f%.cc}").o"; $CXX $FLAGS -c "$f" -o "$o"; LIBS="$LIBS $o"; done
$CXX $FLAGS -c engine/mist_engine.cc -o "$OUT/mist_engine.o"
$CXX $FLAGS -Dmpc_engine=mpc_engine_ref -Dmpc_engine_changed=mpc_engine_changed_ref -c tests/reference/mist_engine_mpc.cc -o "$OUT/mist_engine_mpc.o"
for t in compare_mpc engine_test; do
  $CXX $FLAGS tests/$t.cc $OUT/mist_engine.o $OUT/mist_engine_mpc.o $LIBS -lm -o "$OUT/$t"
  "$OUT/$t"
done
