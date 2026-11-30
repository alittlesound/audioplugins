# Handoff: Mac plug-ins by alittlesound

This is the starting point for the next project: Mac versions of the plug-ins first made for the Akai MPC (Halo, Mist, Alloy, Knots and Droplets), based on Mutable Instruments modules. FMDrum81, the first plug-in in this repo, is finished at version 1.3.0. Read this note before starting.

## Who and what

- Publisher name: **alittlesound**. Repository: `alittlesound/macplugins` (public).
- Test machine: Mac mini (Apple Silicon), mostly **Logic Pro** (Audio Unit). Also owns an Akai MPC Key 37, but does **not** use the MPC software on the Mac, so don't plan any MPC testing.
- Apple signing: **none for now** (no paid Apple developer account). Builds are signed ad hoc. People who download them clear the quarantine flag once (see INSTALL-mac.txt), for example for Logic:
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/<Name>.component`
  A plug-in you build yourself is never quarantined.

## Working rules (from the owner)

1. Do **one plug-in at a time**.
2. Before building, show **screen mockups and wait for approval**. Do the same for later UI changes, such as new sections or a different layout. FMDrum81's mockups are on the design canvas "FMDrum81 panel mockups".
3. Panels should look **roughly like the originals, in the same colours**. They should not be copies of the hardware panels.
4. **Don't** call the plug-ins by the original module names, and **never put "Mutable Instruments"** on them. Use the existing MPC names (Halo, Mist, Alloy, Knots, Droplets) or new names the owner picks.
5. The **sound engines must stay accurate** to the originals. Change the DSP only to port it, and compare the output against the original code where you can.
6. **LFO pages** work the same way as on the MPC versions.
7. Add **presets only if asked**.
8. **Licences first.** The original handoff says LXRXXL Six and the converted plug-ins include **other authors' work**. Before building each plug-in, check the licence of every part (Mutable's eurorack code is mostly MIT, some of it GPL; the MPC conversions may contain other people's code) and whether you need permission. Tell the owner what you find before you start.
9. Show the user results, not process. Explain any choice that affects what they get.

## How FMDrum81 is built (copy this setup)

- **Framework:** iPlug2 at commit `bae0ef8dae862d181e19abfbe38fcab24e36db8e`, built with CMake and Ninja. Formats: VST3, AU, CLAP, plus a standalone app on Linux for screenshots.
- **Folder per plug-in:** `<Plugin>/` holds CMakeLists.txt, config.h, `src/`, `resources/`, `engine/` (the ported DSP with LICENSE and NOTICE), `tests/`, `build-mac.sh`, INSTALL-mac.txt, README.md, LICENSE and NOTICE.md.
- **CI:** `.github/workflows/fmdrum81-mac.yml` runs on `macos-latest` and does the following:
  - builds a universal binary (arm64 + x86_64, macOS 11+) and runs the engine and host tests;
  - runs `auval -v aumu <ID> <MFR>`;
  - opens the **AU editor in a test host** (`tests/au_gui_test.mm`), which fails if the window doesn't open or draws nothing;
  - runs pluginval (strictness 5) on the VST3 and AU;
  - uploads a zip, and publishes a release when a `<plugin>-v*` tag is pushed.
  Copy this workflow for each new plug-in and change the paths and IDs.
- **Mac-specific settings in config.h:** a unique `PLUG_UNIQUE_ID` and `PLUG_MFR_ID 'Alts'`, and AUV2 entry, factory and view class names that are unique for each plug-in.

## Lessons from FMDrum81 (avoid repeating these)

- **Logic caches a plug-in's details by version.** When you change outputs, buses or parameters, raise the version in **all** of these places: `PLUG_VERSION_HEX` and `PLUG_VERSION_STR` in config.h, VERSION in CMakeLists.txt, the plists, and the **`<integer>` version in the AudioComponents entry** of the AU Info.plist. If you miss that last one, auval still reports the old version.
- **Multi-output** (main plus aux or mono buses) passed auval, but in Logic the editor came up blank and the buses showed as stereo. The owner chose **stereo-only**, so don't offer multi-out again unless asked.
- **Redrawing in Logic:** if controls are shown or hidden from inside a control's `IsDirty()`, they aren't redrawn in the same frame. Have the control that changes visibility report the whole window as dirty that frame.
- **Text size:** the owner wanted **6 px more** than iPlug2's usual small sizes. FMDrum81 adds `kFontBump = 6` in its Theme.h. Start new UIs at that size: about 16 px for labels and 17–18 px for buttons at 100% scale.
- **Window scale buttons** (50/100/150/200%) were wanted. Use a large window, about 1600×1000, with **no menu diving**: put every control on screen, with dice buttons to randomize per group, per voice and globally.
- **Patterns and sequencers:** whatever the user edits must survive switching and be saved with the project. Show exactly as many steps as the pattern length.
- **Test without a DAW:** write host-style tests for timing against the DAW transport, loops, state save and load, several instances at once, and bit-exact output against the original code. Run AddressSanitizer on the engine; it found a real overflow in FMDrum81.
- In the Linux dev container, the standalone app plus Xvfb, xdotool and ImageMagick `import` make panel screenshots for checking layouts.

## Where FMDrum81 ended (1.3.0)

The release is tagged `fmdrum81-v1.3.0` on main. Features: the full LXR-02 engine, six voices, sequencer (ratchets with chance, probability, per-lane direction, 16 patterns, song mode, MIDI export and drag), four FX buses (send or insert), one send per voice, a master channel with an insert effect, voice and master meters, randomizers, kit import and export, and window scaling. Still open, on hold by the owner: an "Initialize sound" or "Init voice" menu option.
