# Droplets engine: from MPC to Mac

`droplets_engine.cc`, `droplets_params.h` and `lfo.h` come from Droplets 1.0.0 for MPC
(<https://github.com/alittlesound/akaiplugins>, folder `droplets/src`). `beads/` and `stmlib/` are the same copies of
Emilie Gillet's code that the MPC version uses (folder `droplets/third_party`), with its small changes
(`engine-changes.diff`). They are built with the MPC build's flags that matter to the sound:
`-ffp-contract=off -fwrapv -fno-strict-aliasing`. The processor runs at the module's own rate for each quality
(48, 32 or 24 kHz), as on the MPC.

Changes for the Mac, all in `droplets_engine.cc`:

- The host rate is chosen when the engine is made (`droplets_create(rate)`), so the converters go between the DAW's
  rate and the module's. On the MPC the host rate was always 44.1 kHz. The fixed delay this adds (2.5 ms, plus the
  middle of Worn Cassette's wandering tape delay, 2.5 ms more) is reported to the DAW (`droplets_latency_seconds`).
- `ProcessFloat()` takes and gives float audio with no 16-bit rounding; it is `Process()` without the rounding.
- MIDI notes, which the MPC never gave an insert effect. Two new settings, `midi_pitch` and `midi_seed`:
  - `midi_pitch` (Any channel or 1-16): a note-on on that channel becomes the note Pitch Follow follows, in place of
    the Root knob, and stays until the next note. Until the first note the Root knob is used, as on the MPC.
  - `midi_seed` (Off, Any channel or 1-16; Off by default): notes on that channel hold the SEED gate input high
    while they are held, as a gate into the module's SEED socket would (through the same 2.5 ms delay the module
    puts on that input). A note shorter than one control block still opens it; a new note while one is held
    starts it again. While it is on, the SEED input counts as patched, so Density's job changes as on the module.
    All Notes Off and All Sound Off let it go.
- `droplets_api.h`: plain C entry points for the plug-in, including the note in use, where delay mode holds Density,
  and the settings the engine changes itself (FREEZE let go when the buffer changes; SEED pressed while latched).

`tests/compare_mpc.cc` builds the unchanged MPC file (`tests/reference/droplets_engine_mpc.cc`) next to this one,
plays both the same random sessions (every knob, seed mode, quality, buffer, FREEZE, SEED, delay mode, tempo-synced
and audio-rate LFOs on every destination, saved and reloaded state, tone and noise input, uneven block sizes) and
requires identical 16-bit output, sample for sample, and float output that rounds to the same values.
`tests/engine_test.cc` checks the latency against the reported value at each common rate and quality, the level of
the dry signal, that no block size runs the converters dry, the two MIDI settings, and several instances at once.

The beads and stmlib code keeps a single random-number generator for the whole process (stmlib `Random`), so several
Droplets instances share it, as they did on the MPC.
