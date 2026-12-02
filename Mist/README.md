# Mist 1.0.0 for macOS and Windows

Texture effect: granular, stretch, looping delay and spectral modes, freeze, four buffer qualities, and twelve LFOs
with tempo sync and audio-rate modes. VST3, Audio Unit and CLAP; Apple Silicon and Intel, macOS 11 or later.

The Mac version of [Mist for MPC](https://github.com/alittlesound/akaiplugins/tree/main/mist), with the same sound
engine (checked sample for sample against it) and all its pages on one panel. The LFOs are in a drawer under the
panel: click **LFOs** to open or close it. The names in the drawer's bar switch all the LFOs aimed at that knob off
and on. Numbered squares next to a knob show which LFOs move it; an outlined square means that knob's depth control
is at 0, a grey one that its LFOs are switched off.

New on the Mac: Mist listens to MIDI.

- **Pitch from**: notes on this channel (or any channel) set the note that Pitch Follow follows, in place of the
  Root knob. The last note played stays until the next one; the Root readout shows it with a MIDI tag.
- **Trig from**: notes on this channel (or any) press TRIG. Off by default, so notes only set the pitch unless you
  ask for this. Use a different channel from Pitch from to keep triggers and pitches apart.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt) (including how to send MIDI to an effect in Logic). Build it
yourself: `./build-mac.sh` (needs the Xcode Command Line Tools, CMake and Ninja). Tests without a DAW:
`tests/run_tests.sh`.

Windows (64-bit Windows 10 or 11, VST3 and CLAP): see [INSTALL-windows.txt](INSTALL-windows.txt). It is built and
tested by `.github/workflows/mist-windows.yml` (MSVC; the engine tests run there too).

Licence: MIT ([LICENSE](LICENSE)); third-party code and credits: [NOTICE.md](NOTICE.md).
