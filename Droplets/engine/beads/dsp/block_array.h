// Windows (MSVC) port: MSVC has no variable-length arrays. Droplets runs this code in blocks of at most
// 12 samples (droplets_engine.cc, kMaxBlock), so with MSVC the per-block scratch arrays get a fixed
// size instead. With GCC and Clang nothing changes.
#ifndef BEADS_DSP_BLOCK_ARRAY_H_
#define BEADS_DSP_BLOCK_ARRAY_H_
#include <cassert>
#if defined(_MSC_VER)
#define BEADS_MAX_BLOCK 32
#define BEADS_BLOCK_ARRAY(n) BEADS_MAX_BLOCK
#else
#define BEADS_BLOCK_ARRAY(n) n
#endif
#endif  // BEADS_DSP_BLOCK_ARRAY_H_
