# Mist engine: from MPC to Mac

`mist_engine.cc`, `mist_params.h` and `lfo.h` come from Mist 1.0.1 for MPC
(<https://github.com/alittlesound/akaiplugins>, folder `mist/src`). `clouds/` and `stmlib/` are the same copies of
Emilie Gillet's code that the MPC version uses (folder `mist/third_party`), with its small safety fixes
(`engine-changes.diff`). The texture processor runs at its own 32 kHz, as on the MPC.

Changes for the Mac, all in `mist_engine.cc`:

- The host rate is chosen when the engine is made (`mist_create(rate)`), so the two converters go between the DAW's
  rate and 32 kHz. On the MPC the host rate was always 44.1 kHz. The fixed delay this adds
  (`mist_latency_seconds()`, 2.5 ms) is reported to the DAW, which makes up for it.
- `ProcessFloat()` takes and gives float audio with no 16-bit rounding; it is `Process()` without the rounding.
- MIDI notes, which the MPC never gave an insert effect. Two new settings, `midi_pitch` and `midi_trig`:
  - `midi_pitch` (Any channel or 1-16): a note-on on that channel becomes the note Pitch Follow follows, in place of
    the Root knob, and stays until the next note. Until the first note the Root knob is used, as on the MPC.
  - `midi_trig` (Off, Any channel or 1-16; Off by default): a note-on on that channel presses TRIG, exactly as the
    TRIG button does.
- `mist_api.h`: plain C entry points for the plug-in, including the note in use and FREEZE as the engine has it.

`tests/compare_mpc.cc` builds the unchanged MPC file (`tests/reference/mist_engine_mpc.cc`) next to this one, plays
both the same random sessions (every parameter and mode, FREEZE, TRIG, tempo-synced and audio-rate LFOs on every
destination, Pitch Follow, saved and reloaded state, tone and noise input, uneven block sizes) and requires identical
16-bit output, sample for sample. `tests/engine_test.cc` checks the latency against the reported value at each
common rate, the level of the dry signal, that no block size runs the converters dry, the two MIDI settings, and
several instances at once.

The sanitizer run in CI leaves out two checks, `pointer-overflow` and `float-cast-overflow`: the module's FFT
indexes backwards with an unsigned index (`di[-j]` in `stmlib/fft/shy_fft.h`) and its phase vocoder wraps phases by
casting floats to `uint16_t` (`clouds/dsp/pvoc/frame_transformation.cc`). Both give the same result on every
processor Mist runs on and are left as they are, so the sound stays identical to the MPC version.
