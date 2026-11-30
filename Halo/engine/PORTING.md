# Halo engine: from MPC to Mac

`halo_engine.cc`, `halo_params.h` and `lfo.h` come from Halo 1.0.0 for MPC
(<https://github.com/alittlesound/akaiplugins>, folder `halo/src`). `rings/` and `stmlib/` are the same copies of
Emilie Gillet's code that the MPC version uses, with its small changes (`engine-changes.diff`, against
pichenettes/eurorack `f4cfa7697095a28d292bff758beb51deb49b5a86`).

Changes for the Mac, all in `halo_engine.cc` and none in the sound:

- The output rate is chosen when the engine is made (`halo_create(rate)`), so the converter goes from the
  resonator's native 48 kHz to whatever the DAW runs at. On the MPC it was always 44.1 kHz.
- `RenderFloat()` gives float output with no 16-bit rounding. It is `Render()` without the rounding.
- `halo_api.h`: plain C entry points for the plug-in.

`tests/compare_mpc.cc` builds the unchanged MPC file (`tests/reference/halo_engine_mpc.cc`) next to this one,
plays both the same random sessions (parameter changes, notes, pitch bends, saved and reloaded state, tempo-synced
LFOs, uneven block sizes) and requires identical 16-bit output, sample for sample, and float output that rounds to
the same values.

One thing to know: the rings code keeps a single random-number generator for the whole process (stmlib
`Random`), so several Halo instances share it, as they did on the MPC.
