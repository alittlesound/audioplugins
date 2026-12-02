# Droplets 1.0.0 for macOS and Windows

Granular processor and multi-tap delay: grains or delay taps from a live buffer, Seed and Freeze, four recording
qualities from clean digital to worn cassette, and twelve LFOs with tempo sync and audio-rate modes. VST3, Audio Unit
and CLAP; Apple Silicon and Intel, macOS 11 or later.

The Mac version of [Droplets for MPC](https://github.com/alittlesound/akaiplugins/tree/main/droplets), with the same
sound engine (checked sample for sample against it) and all its pages on one panel. Turn Size fully right for delay
mode; the labels change with the mode, as the module's controls do. The LFOs are in a drawer under the panel: click
**LFOs** to open or close it. The names in the drawer's bar switch all the LFOs aimed at that control off and on.
Numbered squares next to a control show which LFOs move it; an outlined square means that control's depth knob is at
0, a grey one that its LFOs are switched off.

New on the Mac: Droplets listens to MIDI.

- **Pitch from**: notes on this channel (or any channel) set the note that Pitch Follow follows, in place of the
  Root knob. The last note played stays until the next one; the Root readout shows it with a MIDI tag.
- **Seed from**: notes on this channel (or any) play the SEED input, as a cable in the module's SEED socket would:
  each note starts a grain, and in delay mode the notes set the clock. Off by default.

Worn Cassette's tape wobble is a wandering delay of up to 5 ms; the plug-in reports its middle to the DAW.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt) (including how to send MIDI to an effect in Logic and Ableton Live).
Build it yourself: `./build-mac.sh` (needs the Xcode Command Line Tools, CMake and Ninja). Tests without a DAW:
`tests/run_tests.sh`.

Windows (64-bit Windows 10 or 11, VST3 and CLAP): see [INSTALL-windows.txt](INSTALL-windows.txt). It is built and
tested by `.github/workflows/droplets-windows.yml` (MSVC; the engine tests run there too).

Licence: MIT ([LICENSE](LICENSE)); third-party code and credits: [NOTICE.md](NOTICE.md).
