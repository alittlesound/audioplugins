// FMDrum81 - export a pattern as a Standard MIDI File
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <vector>
#include <cstdint>
#include "fmd_api.h"

namespace fmd {
// One pass through `pattern` (the length of its longest track), 96 ppq, one note per voice trigger note.
// Ratchets and micro-timing are written out; probabilities are not applied (every active step is written).
std::vector<uint8_t> PatternToMidi(const FmdApi& api, int pattern, double tempo);
}
