# Knots engine: from MPC to Mac

`knots_engine.cc`, `knots_params.h` and `lfo.h` come from Knots 1.0.1 for MPC
(<https://github.com/alittlesound/akaiplugins>, folder `knots/src`). `braids/` and `stmlib/` are the same copies of
Emilie Gillet's code that the MPC version uses, with its small safety fixes (`engine-changes.diff`, against
pichenettes/eurorack `f4cfa7697095a28d292bff758beb51deb49b5a86`). They are built with the MPC build's flags that
matter to the sound: `-ffp-contract=off -fwrapv -fno-strict-aliasing`.

Changes for the Mac, in `knots_engine.cc` and `knots_params.h`:

- The output rate is chosen when the engine is made (`knots_create(rate)`), so the converter goes from the
  oscillator's native 96 kHz to whatever the DAW runs at. On the MPC it was always 44.1 kHz.
- `RenderFloat()` gives float output with no 16-bit rounding. It is `Render()` without the rounding.
- A new LFO destination, **Decay**, added at the end of the list, and a new knob, `decay_start` ("LFO start").
  While an LFO is aimed at Decay, the envelope's decay sweeps up from the start step, each LFO adding up to
  Amount x 15 steps as its wave goes from bottom to top; the Decay knob takes over again when no LFO is aimed at it.
  The sweep moves through the module's own 128-entry decay table (the knob's 16 steps are every 8th entry), and the
  envelope code itself is unchanged.
- `knots_api.h`: plain C entry points for the plug-in, including the model sounding now and HOLD as the engine has it.

`tests/compare_mpc.cc` builds the unchanged MPC file (`tests/reference/knots_engine_mpc.cc`, with its parameter
header renamed `knots_params_mpc.h`) next to this one, plays both the same random sessions (every parameter, notes,
pedal, pitch bend, PLAY, HOLD, All Notes/Sound Off, saved and reloaded state, tempo-synced LFOs on every MPC
destination, uneven block sizes) and requires identical 16-bit output, sample for sample, and float output that
rounds to the same values. `tests/engine_test.cc` checks the Decay destination's range and that it changes the sound.

The braids and stmlib code keeps a single random-number generator for the whole process (stmlib `Random`), so several
Knots instances share it, as they did on the MPC.
