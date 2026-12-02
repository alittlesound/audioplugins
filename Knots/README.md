# Knots 1.0.2 for macOS and Windows

Digital oscillator voice: 48 models on a segment display, up to four notes at once, an attack/decay envelope, bit and
rate reduction, scales, and eight LFOs with tempo sync and audio-rate modes. VST3, Audio Unit and CLAP; Apple Silicon
and Intel, macOS 11 or later.

The Mac version of [Knots for MPC](https://github.com/alittlesound/akaiplugins/tree/main/knots), with the same sound
engine (checked sample for sample against it) and all its pages on one panel: oscillator, envelope and setup. Click the
display to choose from the 48 models, or turn the Model knob. The LFOs are in a drawer under the panel: click **LFOs**
to open or close it. Numbered squares next to a knob show which LFOs move it; an outlined square means that knob's
depth control is at 0.

New on the Mac: **Decay** is an LFO destination. The decay sweeps up from the Decay knob's step by up to Amount x 15
steps (Decay at 0 and Amount at 50 %: steps 0 to 7½); the Decay readout shows the range swept.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt). Build it yourself: `./build-mac.sh` (needs the Xcode Command Line
Tools, CMake and Ninja). Tests without a DAW: `tests/run_tests.sh`.

Windows (64-bit Windows 10 or 11, VST3 and CLAP): see [INSTALL-windows.txt](INSTALL-windows.txt). It is built and
tested by `.github/workflows/knots-windows.yml` (MSVC; the engine tests run there too).

Licence: MIT ([LICENSE](LICENSE)); third-party code and credits: [NOTICE.md](NOTICE.md).
