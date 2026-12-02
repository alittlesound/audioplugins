# Halo 1.0.2 for macOS and Windows

Resonator instrument: six resonator models (Modal, Sympathetic Strings, Inharmonic String, FM Voice, Quantized
Chords, String + Reverb) played from MIDI notes, one, two or four voices, and eight LFOs with tempo sync and
audio-rate modes. VST3, Audio Unit and CLAP; Apple Silicon and Intel, macOS 11 or later.

The Mac version of [Halo for MPC](https://github.com/alittlesound/akaiplugins/tree/main/halo), with the same sound
engine (checked sample for sample against it) and the same controls on one panel. The LFOs are in a drawer under
the panel: click **LFOs** to open or close it (the window grows to make room). Next to each knob, small numbered
squares show which LFOs move it; an outlined square means that knob's attenuverter is at 0, so the LFO has no
effect until you turn the attenuverter.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt). Build it yourself: `./build-mac.sh` (needs the Xcode Command
Line Tools, CMake and Ninja). Tests without a DAW: `tests/run_tests.sh`.

Windows (64-bit Windows 10 or 11, VST3 and CLAP): see [INSTALL-windows.txt](INSTALL-windows.txt). It is built and
tested by `.github/workflows/halo-windows.yml` (MSVC; the engine tests run there too).

Licence: MIT ([LICENSE](LICENSE)); third-party code and credits: [NOTICE.md](NOTICE.md).
