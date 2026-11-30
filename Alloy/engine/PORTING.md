# Alloy engine: from MPC to Mac

`alloy_engine.cc`, `alloy_params.h` and `lfo.h` come from Alloy 1.0.0 for MPC
(<https://github.com/alittlesound/akaiplugins>, folder `alloy/src`). `elements/` and `stmlib/` are the same copies of
Emilie Gillet's code that the MPC version uses (folder `alloy/third_party`), with its one small fix
(`engine-changes.diff`), and one more for the Mac: in Dark Voice, a negative FM amount turned into an unsigned
number is clamped to 0 the way the module's processor, the MPC and Apple Silicon do it (Intel processors would wrap
it instead), so every Mac sounds like the original. The voice runs at its own 32 kHz, as on the MPC.

Changes for the Mac, all in `alloy_engine.cc`:

- The output rate is chosen when the engine is made (`alloy_create(rate)`), so the converter goes from 32 kHz to
  whatever the DAW runs at. On the MPC it was always 44.1 kHz.
- `RenderFloat()` gives float output with no 16-bit rounding. It is `Render()` without the rounding.
- `alloy_api.h`: plain C entry points for the plug-in, including HOLD as the engine has it (All Sound Off lets it go).

Nothing in the sound changed: the Mac panel's labels (the Dark Voice hints) and the LFO switches are the plug-in's.

`tests/compare_mpc.cc` builds the unchanged MPC file (`tests/reference/alloy_engine_mpc.cc`) next to this one, plays
both the same random sessions (every parameter, all four models, notes, pedal, pitch bend, PLAY, HOLD, All
Notes/Sound Off, saved and reloaded state, tempo-synced and audio-rate LFOs on every destination, uneven block sizes)
and requires identical 16-bit output, sample for sample, and float output that rounds to the same values.
`tests/engine_test.cc` checks every common rate, block sizes, state, several instances, HOLD, every model sounding,
and PLAY and slurred notes.

The elements and stmlib code keeps a single random-number generator for the whole process (stmlib `Random`), so
several Alloy instances share it, as they did on the MPC.
