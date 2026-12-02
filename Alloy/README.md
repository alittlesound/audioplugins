# Alloy 1.0.0 for macOS and Windows

Modal synthesis voice: bow, blow and strike exciters into a resonator (Modal, String, Sympathetic Strings, and the
module's hidden Dark Voice), and sixteen LFOs with tempo sync and audio-rate modes. VST3, Audio Unit and CLAP; Apple
Silicon and Intel, macOS 11 or later.

The Mac version of [Alloy for MPC](https://github.com/alittlesound/akaiplugins/tree/main/alloy), with the same sound
engine (checked sample for sample against it) and both its pages on one panel: the exciter on the left, laid out in
columns as on the module, and the resonator on the right. With Dark Voice chosen, the controls' hints show their jobs
in that voice. The LFOs are in a drawer under the panel: click **LFOs** to open or close it. The names in the drawer's
bar switch all the LFOs aimed at that control off and on. Numbered squares next to a control show which LFOs move it;
an outlined square means that control's ATT knob (or the FM knob) is at 0, a grey one that its LFOs are switched off.

**Init all** (click twice) puts every setting back to its default; **Randomize all** keeps the result playable: there
is always something to set the resonator ringing, Damping stops short of endless ringing, and the attenuverters stay
modest.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt). Build it yourself: `./build-mac.sh` (needs the Xcode Command Line
Tools, CMake and Ninja). Tests without a DAW: `tests/run_tests.sh`.

Windows (64-bit Windows 10 or 11, VST3 and CLAP): see [INSTALL-windows.txt](INSTALL-windows.txt). It is built and
tested by `.github/workflows/alloy-windows.yml` (MSVC; the engine tests run there too).

Licence: MIT ([LICENSE](LICENSE)); third-party code and credits: [NOTICE.md](NOTICE.md).
