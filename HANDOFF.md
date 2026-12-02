# Handoff: audio plug-ins by alittlesound (Mac and Windows)

This is the starting point for the next project: Mac versions of the plug-ins first made for the Akai MPC (Halo, Mist, Alloy, Knots and Droplets), based on Mutable Instruments modules. FMDrum81, the first plug-in in this repo, is finished at version 1.3.0. Read this note before starting.

## Who and what

- Publisher name: **alittlesound**. Repository: `alittlesound/audioplugins` (public).
- Test machine: Mac mini (Apple Silicon), mostly **Logic Pro** (Audio Unit). Also owns an Akai MPC Key 37, but does **not** use the MPC software on the Mac, so don't plan any MPC testing.
- Apple signing: **none yet**. The owner bought the Apple Developer membership (December 2026); activation was still pending. Until signing is set up, builds are signed ad hoc. People who download them clear the quarantine flag once (see INSTALL-mac.txt), for example for Logic:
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

## Halo (second plug-in, 1.0.0) - what carries over to Mist, Droplets, Knots and Alloy

- **Engine reuse:** each MPC engine (`akaiplugins/<name>/src/<name>_engine.cc`) is used almost as is: add an output-rate
  `CreateAt(rate)`, a float `RenderFloat()`, and plain C entry points (`<name>_api.h`). Keep an untouched copy in
  `tests/reference/` and compare 16-bit output sample for sample (`tests/compare_mpc.cc`). The rings/clouds/... code
  keeps one random generator per process (stmlib `Random`), so run each compared session separately after
  `stmlib::Random::Seed(0x21)`.
- **Parameters:** iPlug parameters in the MPC order, minus display-only ones (`lfoN_caption`); the audio thread sends
  changed values to the engine as the MPC string keys once per block. Value texts copy the MPC `*_display` code.
- **LFO drawer** (approved for all five): a bar under the panel; opening it grows the window (Halo: 790 -> 1220 at
  100%) with `GetUI()->Resize`, drawer controls in group "drawer", shown or hidden from the click, never from `IsDirty()`.
  Open/closed and the window size are saved in the state chunk after the parameters.
- **LFO tags:** "LFO" + one numbered square per LFO aimed at a knob; filled when it reaches the knob, outlined when the
  knob's attenuverter is at 0 (in Halo an LFO only reaches a knob through its attenuverter). The closed drawer bar lists
  them grouped by knob. Alloy's 16 LFOs may need two rows of squares: show that in its mockup.
- **Text:** Titillium Web (TTF from google/fonts, OFL). NanoVG sizes text by line height, which for Titillium is 1.521 em:
  `Theme.h` multiplies the mockup's CSS sizes by `kEmToNvg`. NanoVG measures ink, not advance: letter-spaced headings
  measure each prefix with a "|" after it.
- **Window size (owner's request after 1.0.0):** choices are 75/100/150/200% where "100%" draws the 1600-wide layout at
  0.75 (1200 points; the owner's 2560x1440 screen with the Dock showing needs that). At 75% text is drawn 25% larger
  (`TextBoost`) and shrinks to fit (`Fit`, `DrawSpaced`). Keep layout heights multiples of 16 so every size is whole
  pixels. Use these sizes for the other four.
- **Background:** don't use `AttachPanelBackground` with a window that grows: it only covers the first size, and Logic
  shows the rest pink. Attach a background control covering the largest (drawer open) size.
- **CI:** a branch push from the session did not start the workflow; opening a (draft) pull request did.
  `au_gui_test.mm` now also plays a note and clicks the drawer button and checks the editor grows.
- **Effects (Mist, Droplets):** the owner wants MIDI in, so Pitch Follow follows the played note (Root when none is held).
  In AU that means type `aumf` (Logic: MIDI-controlled effect, chosen from the plug-in header's MIDI menu); in config.h
  `PLUG_TYPE 2` and `PLUG_DOES_MIDI_IN 1`. Change `auval -v aumf ...` and the AU test's component type to match.

## Knots (third plug-in, 1.0.1)

- Same setup as Halo. Engine flags from the MPC build matter: `-ffp-contract=off -fwrapv -fno-strict-aliasing`
  (CMake and `tests/run_tests.sh`). Check each MPC `build.sh` for its own flags before porting.
- The MPC reference copy includes `<name>_params_mpc.h` (the unchanged MPC header) when the Mac version changes the
  params header, so the comparison builds the true original.
- Owner's addition: LFO destination **Decay**: the sweep goes up from the Decay knob's step by Amount x 15 steps
  (the owner tried a separate start knob first and dropped it). Added at the end of the destination list.
- `DrawSpaced` splits text into UTF-8 letters (it split bytes before, which dropped "·" and "›").
- Displays that show what the engine is doing (the model sounding) must fall back to the parameter when that is the
  same thing: in Logic an idle instrument may not be processed, so engine-reported values go stale.
- Titillium Web has no "▸" or "→": use "›" and "–". Check new symbols with fontTools before using them.
- Engine-initiated parameter changes (HOLD let go by All Sound Off) go through an atomic flag and `OnIdle()`.

## Owner's requests after Knots 1.0.1 (apply to every plug-in from now on)

- **Drawer bar chips are on/off buttons** for all plug-ins: a click switches every LFO aimed at that destination off or on
  (settings kept; sent to the engine as destination "None" while off). One saved, automatable parameter per destination,
  "LFOs to <dest>", added at the end of the parameter list. Off: chip grey with a line through, squares grey.
- **Init all** button (top bar, left of WINDOW; second click within 3 s confirms) on Knots and Alloy; not on Halo.
  Window size and drawer stay.
- Randomizers must not make wild settings the owner can't trace: Knots' envelope-to-pitch is now seldom and small.
- Knots' Range has no LFO option on the Mac (it was three octaves down with no DC filter: not useful in a DAW).

## Mist (fourth plug-in, 1.0.0)

- An effect that takes MIDI: `PLUG_TYPE 0` + `PLUG_DOES_MIDI_IN 1` makes the AU an `aumf` (MIDI-controlled effect;
  plist type `aumf`, `auval -v aumf MiSt Alts`). `PLUG_CHANNEL_IO "1-2 2-2"`; a mono input is copied to both sides.
  Latency (the two 32 kHz converters' prefill, 80/32000 s) is reported with `SetLatency` in `OnReset`.
- MIDI (owner's design): **Pitch from** (Any / 1-16) - note-ons set the note Pitch Follow follows, sticky, Root knob
  until the first note; the Root readout shows the note with a green MIDI tag. **Trig from** (Off / Any / 1-16,
  default Off) - note-ons press TRIG. Both are engine settings (`midi_pitch`, `midi_trig`), so they are saved.
- Panel: 9 knob cards + an Input/Root card holding the two MIDI dropdowns; mode, quality, FREEZE, TRIG in a strip;
  dice next to MODE randomizes the nine knobs and the mode. No Init all on Mist. Drawer: 12 LFO cards in two rows of
  six, chips per destination as on Knots. Heights 816 closed, 1440 open (1200 x 612 / 1080 at 100%).
- FREEZE and TRIG are not restored from a saved state (they come back off). FREEZE released by the engine reaches
  the UI through an atomic flag and `OnIdle`, as Knots' HOLD.
- Knots `config.h` still says `PLUG_HEIGHT 800` and an old size in its comment (the real size, 1088, comes from
  Knots.h); fix it with the next Knots version bump.
- Next: Droplets (effect with MIDI; same two channel menus fit), then Alloy (16 LFOs, Init all, chips).

## Droplets (fifth plug-in, 1.0.0)

- Same setup as Mist (effect with MIDI, `aumf`, `auval -v aumf DrPl Alts`). MIDI: **Pitch from** (as Mist) and
  **Seed from** (Off / Any / 1-16, default Off): held notes hold the SEED gate input high, as a gate in the module's
  socket; while it is on, Seed counts as patched (Density's job changes).
- The labels follow the module's modes, worked out on the UI side from the parameters (`Droplets::CurrentViews`,
  `DropletsParams.h`: `Hint`, `AttenLabel`, `KnobText`, ported from the engine's `KnobDisplay`), so they are right
  without audio running. Delay mode's held Density comes from the engine (`droplets_density_held`).
- The engine changes two settings itself: FREEZE let go when the quality or buffer changes, and SEED pressed while
  latched switches to Gated. Both come from `droplets_changed` after each block and reach the UI through `OnIdle`.
- Latency depends on the quality: Worn Cassette's wow and flutter is a wandering 0-5 ms delay; its middle (2.5 ms)
  is added. `SetLatency` is called again when the quality changes.
- No Init all, no knob dice (owner approved the mockup without them); Randomize all keeps Pitch on its notches,
  delay mode one time in six, Feedback and Reverb at most 60 %.
- Heights 880 closed, 1504 open (1200 x 660 / 1128 at 100%).
- Next: Alloy (16 LFOs, Init all, chips). Then release Mist, Droplets and Alloy together (owner's wish).

## Alloy (sixth plug-in, 1.0.0)

- Instrument, set up like Knots (`aumu AlLy Alts`); engine changes only CreateAt, RenderFloat and the C API. The MPC
  build used no special float flags for Alloy, so none are used here.
- Panel: exciter in the module's columns (Contour / Velocity / Strength; Bow; Blow + Flow; Strike + Mallet; the three
  timbres), resonator on the right (model buttons; Geometry, Brightness, Damping; Position, Space, FM; Coarse, Fine,
  Volume). Dark Voice changes the hints (`Hint()` in AlloyParams.h). Init all and Randomize all in the top bar.
- 16 LFOs in two rows of eight compact cards (186 x 296). The chip bar shrinks its text when the chips would not fit.
- Heights 864 closed, 1488 open (1200 x 648 / 1116 at 100%).
- Owner's plan: release Mist, Droplets and Alloy together (tags mist-v1.0.0, droplets-v1.0.0, alloy-v1.0.0 on main).

## Windows versions (started December 2026 with FMDrum81)

- Formats: **VST3 and CLAP, x64**. No AU; the standalone app is not built on Windows. Built on GitHub's
  `windows-latest` runner (`.github/workflows/<plugin>-windows.yml`) with Ninja and the MSVC compiler (ilammy/msvc-dev-cmd sets up the environment).
- `resources/main.rc` (from the iPlug2 template) embeds the font and version info into the DLL (iPlug2 finds fonts there, not in the
  bundle). Raise **FILEVERSION, PRODUCTVERSION and the two version strings in main.rc** together with the other version places.
- CMake for Windows: `/utf-8` (MSVC otherwise misreads "·", "›" ...), `_USE_MATH_DEFINES` (M_PI) and `NOMINMAX`.
- **FMDrum81's engine copies on Windows:** there is no `ld -r` for COFF, so `build_engines.py` compiles the firmware
  once with clang-cl (it is GNU C; MSVC's own compiler would not take it) and makes each copy's object files with
  `llvm-objcopy --redefine-syms` (every defined symbol becomes `fmd<k>__<name>`), checks that each copy defines only
  its own names, and packs all copies plus LLVM's `clang_rt.builtins` (the half-float helpers the reverb needs) into
  `fmd_engines_win.lib`. Only the C engine uses the runner's standalone LLVM; its clang is too old for Visual Studio
  2026's C++ library, so all C++ (plug-in, tests, test host) is compiled with MSVC's `cl`. MSVC-ABI compilers don't emit a C `inline` function that only other files call, so
  `setDistortionShape` lost its `__inline` under `FMD_DESKTOP`.
- The engine's file access (`engine/port/src/fmd_ff.c`) has a Windows branch; the Win32 calls are in `fmd_hostfs_win.c`
  (`<windows.h>` clashes with the FatFs type names): UTF-8 paths through the wide-character
  API, `FindFirstFileW` for folder listings, a small wildcard matcher instead of `fnmatch`. Data folder:
  `%APPDATA%\FMDrum81`.
- `tools/windows/clap_win_test.cpp` (shared by all six; it was FMDrum81's `tests/clap_win_test.cpp`) is the Windows
  counterpart of `au_gui_test.mm`: loads the CLAP, plays notes (and feeds a test signal into an effect's input) and
  fails on silence, opens the editor, saves a screenshot and fails if it is blank. Optional `--size W H` checks the
  editor size; `--drawer X Y OPEN_H open.bmp` clicks the LFOs button and checks the editor grows. The runner's screen is 1024x768, so the
  screenshot shows the top-left part of the panel. The runner has no GPU, so the
  workflow puts Mesa's software OpenGL (`pal1000/mesa-dist-win`) next to the test host.
- **Signing on Windows** is optional (DAWs load unsigned plug-ins). If wanted later: Azure Artifact Signing
  (formerly Trusted Signing), signed in CI with secrets, mainly worth it for an .exe installer.

### The other five on Windows (December 2026)

All five build with MSVC `cl` (engines included), as planned. What it took:
- **`engine/msvc_compat.h`** (each plug-in), force-included (`/FI`) into the engine and its tests: defines
  `__attribute__(x)` away for MSVC (stmlib's `always_inline` hints, `weak` in `mpc/engine.h`, the hardware's
  section placement). Nothing calls the weak functions through a null check, so plain declarations are fine.
- **Engine flags:** `/O2 /fp:precise /w` (`/fp:precise` never fuses multiply-adds, which `-ffp-contract=off` asked
  for on the Mac; MSVC does no type-based alias analysis).
- **Empty lookup tables** (`resources.cc` in Halo, Droplets, Alloy) get one `NULL` entry under `_MSC_VER`: MSVC
  rejects zero-size arrays. The tables are unused.
- **Droplets (beads):** variable-length scratch arrays get a fixed size of 32 under MSVC (`beads/dsp/block_array.h`;
  the engine's blocks are at most 12 samples). The 12-bit delay-line items were `int16_t x : 12` bit-fields packed
  into 3 bytes with GCC's `packed`; MSVC would make them 4 bytes and so shorten the delay buffer. Under `_MSC_VER`
  they are packed by hand into 3 bytes (`Packed12x2` in `delay_line.h`): checked equal to GCC's for all 16.7 million
  value pairs, and the whole engine built with these Windows branches (on Linux, `-D_MSC_VER`) gives output identical
  to the normal build over all 16 comparison sessions.
- **Pre-check without Windows:** `g++ -std=c++14 -pedantic-errors -fsyntax-only -D_MSC_VER=1940 -include
  engine/msvc_compat.h ...` on every engine and test file finds what MSVC will reject (VLAs, zero-size arrays). The
  dev container can also install `g++-mingw-w64-x86-64-posix` to compile-check the test host.
- **`resources/main.rc`** embeds the three Titillium fonts with the real version and copyright.
- **Engine tests on Windows:** `tools/windows/run_engine_tests.py <Plugin>` builds `compare_mpc` and `engine_test` with
  the plug-in's MSVC flags (sources read from its CMakeLists.txt) and runs them.
- **Workflows:** `<plugin>-windows.yml` per plug-in (also callable). **`bundle-windows.yml`** runs all six and uploads
  one artifact, `alittlesound-windows-plugins` (six zips and READ-ME-FIRST.txt). Start it with Run workflow on the
  Actions page (once it is on main), or by adding the label `windows-bundle` to a pull request.
- No plug-in except FMDrum81 reads or writes files, so there are no data folders to move.

### Working notes from this round
- GitHub artifacts and the blob storage they live on are not reachable from Claude's workspace; job logs are. To see
  a screenshot, a temporary step printed it as base64 into the log.
- Mac jobs sometimes fail with "The job was not acquired by Runner" (no Mac machine free). That is not a code
  failure: re-run. A push to a branch with an open PR starts every Mac workflow twice (push + pull_request) and a PR
  update starts all six; cancel the runs that aren't needed.

