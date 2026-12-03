# MIDI Plug-in Host-Loading Investigation

**Repository:** `alittlesound/audioplugins`  
**Base branch:** `oddstep`  
**Investigation branch:** `fix/plugin-host-loading-investigation`  
**Date:** 2026-12-03

## Reported symptoms

- Logic Pro: the Oddstep AU editor window opens, but the editor is blank except for the plug-in name.
- Ableton Live: Oddstep VST3 is disabled and Live reports: “This VST3 plug-in could not be opened.”
- The user's Mac uses Apple silicon.
- The Ableton disabled-plug-in details identify track `9-Oddstep` but provide no lower-level error or code.

The supplied screenshots demonstrate these symptoms for Oddstep. They do not establish that Oddstep One and OddArp fail identically.

## Branch and change policy

This investigation is isolated on `fix/plugin-host-loading-investigation`, created from `oddstep`. The original `oddstep` branch has not been modified.

## Existing CI results

The three supplied GitHub Actions runs previously reported success. Their workflows include build/test stages and automated AU/VST3 validation. Passing CI validation does not guarantee successful loading in the user's exact DAW versions or correct GUI rendering on the user's Mac.

## Source findings

### MIDI-effect configuration

All three plug-ins are configured as MIDI effects:

- `PLUG_CHANNEL_IO "0-0"`
- `PLUG_TYPE 2`
- MIDI input and output enabled
- UI enabled
- AU component type `aumi`

The AU component identifiers are distinct:

| Plug-in | AU subtype | AU factory | VST3 bundle identifier |
|---|---|---|---|
| Oddstep | `OdSp` | `Oddstep_Factory` | `com.alittlesound.vst3.Oddstep` |
| Oddstep One | `OdS1` | `OddstepOne_Factory` | `com.alittlesound.vst3.OddstepOne` |
| OddArp | `OdAr` | `OddArp_Factory` | `com.alittlesound.vst3.OddArp` |

The three `config.h` files set `VST3_SUBCATEGORY` to `Instrument|Generator`, despite the plug-ins being configured as MIDI effects. This is a configuration inconsistency worth checking against the iPlug2/VST3 requirements; it is not yet proven to cause Live's load failure.

### Shared editor implementation

- Oddstep One reuses the editor and plug-in implementation from `../Oddstep/src`, with `ODD_SINGLE` enabled.
- OddArp reuses Oddstep's shared UI controls and theme.
- A defect in shared UI code or resource handling could therefore affect multiple plug-ins.

Oddstep's editor loads Titillium Web font resources before building controls. The packaged AU and VST3 bundles should be inspected to confirm that the fonts are included in the location expected by iPlug2.

### Existing AU GUI test

`Oddstep/tests/au_gui_test.mm` instantiates the AU, opens its Cocoa editor view, captures an image, and applies a basic pixel-brightness threshold. That threshold is not a strong assertion that the sequencer controls, labels, and grid have actually rendered. A mostly empty or incorrectly rendered editor might still pass. The test should check meaningful UI regions or compare against a known-good render, and preserve screenshots as CI artifacts.

## Recommended diagnostics

These checks have not yet been run on the user's Mac.

1. Open Ableton's disabled-plug-in details and record any expanded diagnostic text. The current screenshot contains only the generic load failure.
2. Inspect the installed VST3 executable architecture with `file`; confirm `arm64` or a universal binary containing `arm64`.
3. Inspect `Info.plist`, signature details using `codesign -dv --verbose=4`, and quarantine attributes. Do not assume signing or quarantine is the cause without evidence.
4. Validate the installed AU directly using `auval -v aumi OdSp Alts` and retain the complete output.
5. Capture relevant Ableton/Logic and macOS diagnostic logs at plug-in load time.
6. Inspect the packaged AU/VST3 resource layout, especially the font resources.
7. Strengthen the AU GUI test so it verifies representative UI regions rather than merely detecting a small amount of brightness.
8. Verify the correct VST3 subcategory for an iPlug2 MIDI processor and adjust consistently if required.

## Information still needed

- Ableton Live version.
- Whether the bundles came from CI downloads or were built locally.
- Output of `file` for the installed VST3 executable.
- Output of `auval -v aumi OdSp Alts`.
- Whether Oddstep One and OddArp show the same symptoms.

## Files previously inspected

- `Oddstep/config.h`, `OddstepOne/config.h`, `OddArp/config.h`
- AU and VST3 Info.plist files for all three plug-ins
- The three plug-in CMakeLists files
- Oddstep plug-in and shared UI source
- OddArp plug-in source
- `Oddstep/tests/au_gui_test.mm`
- macOS installation instructions

## Current conclusion

There are concrete investigation targets: the VST3 category metadata, the AU GUI test's weak visual assertion, and packaged font resources. The current evidence does not establish a single root cause. No plug-in source code has been changed in this investigation commit.


## CI artifact inspection (2026-12-03)

Inspected the three actual macOS Actions job logs and downloaded the published ZIP artifacts.

- All three workflows ran on an Apple-silicon GitHub Actions image.
- The VST3 and AU executables in the packages are universal Mach-O binaries containing both `arm64` and `x86_64`.
- The build logs show `codesign --verify --deep --strict` passing for the installed bundles.
- The Titillium Web font files are present in each plug-in bundle's `Contents/Resources`.
- `auval` passes for all three AU components.
- `pluginval` completes VST3 and AU scanning, cold/warm open, state, automation, and bus tests for all three plug-ins.
- The Oddstep AU GUI test artifact contains a full 1200 × 836 screenshot with the complete sequencer UI rendered. The after-click screenshot also records the step interaction. This is stronger evidence than the test's current pixel-brightness threshold alone.

These findings make an Apple-silicon architecture mismatch or missing font resource in the CI package less likely. They do not prove that the user's installed files are identical to these packages or that the same build loads in their exact DAW versions.

### Clean-package comparison

The exact CI-produced packages were downloaded and inspected:

- `Oddstep-mac.zip`
- `OddstepOne-mac.zip`
- `OddArp-mac.zip`

These are suitable for a controlled clean-install comparison on the user's Mac. Before installing, remove/backup old copies from the user plug-in folders, install one package, clear quarantine only if macOS marks it, then rescan the DAW. This should be done one plug-in at a time to avoid duplicate or stale bundles.

### Revised working hypothesis

The user's Logic screenshot (a compact editor window with only the plug-in name visible) differs substantially from the full editor rendered by the CI AU GUI host. The user's Ableton error is generic and does not identify a VST3 load stage. Highest-value next checks are:

1. Confirm whether the user installed the CI ZIPs or a different build/download.
2. Compare installed bundle version/build identity and architecture against the CI packages.
3. Test a clean install of the exact CI package.
4. Capture macOS plug-in load diagnostics and exact DAW versions if the clean CI package reproduces the failure.

No plugin source code has been modified yet; this phase is narrowing the failure before choosing a code change.


## User installation clarification (2026-12-03)

The user confirmed that they downloaded the ZIP files from the GitHub Actions artifact downloads and copied the plug-ins into the macOS system Audio Plug-Ins folder. This confirms the installed builds originated from the CI artifacts. The exact destination path and whether the individual bundle folders were copied into their format-specific subfolders still need confirmation.


## AU-focused investigation (2026-12-03)

The user asked to prioritize the Audio Units in Logic and defer VST3 investigation. The user installed the GitHub Actions ZIP artifacts into the macOS system Audio Plug-Ins folder. The custom Ableton VST3 directory is out of scope for this phase.

### AU source review

Reviewed the AU GUI test, AU component plist, editor setup, shared UI controls, and theme:

- Oddstep/config.h declares a MIDI processor with no audio channels, MIDI input/output, and PLUG_HAS_UI 1.
- Oddstep-AU-Info.plist declares AU type aumi, subtype OdSp, manufacturer Alts, and factory Oddstep_Factory.
- The plug-in constructor installs mMakeGraphicsFunc and mLayoutFunc; the latter calls BuildUI when the graphics control count is zero.
- BuildUI attaches custom IControl subclasses (grid, lanes, inspector, buttons, scale picker). Drawing uses iPlug2 IGraphics and Titillium Web font names.
- The AU GUI test obtains the Cocoa view from kAudioUnitProperty_CocoaUI, checks the expected 1200 x 804 editor size, and captures a screenshot.

### Important test-quality concern

The GUI test currently treats light >= 1000 sampled bright pixels as proof that the editor drew. That is not a semantic check of the actual controls. Window chrome, a blank light background, or a partial render can contribute bright pixels. The test should eventually verify multiple known UI regions or use a controlled reference image/perceptual comparison. The existing CI screenshot showing a full UI is useful evidence, but the pass/fail assertion itself is weak.

### Current AU hypothesis

The AU component is discovered and Logic opens an editor window, so this does not look like a simple missing-AU registration problem. Remaining possibilities include:
- iPlug2 Cocoa view / IGraphics attachment or draw lifecycle behaving differently in Logic than in the test host;
- UI construction or drawing failing after the view is created;
- a Logic-specific editor scale/resize or graphics backend interaction;
- stale/duplicate AU registration causing Logic to load a different installed copy than expected.

The existing evidence does not yet identify which one is responsible. No speculative source change has been made.

### Next diagnostic requested

On the user's Mac, run the following in Terminal and paste the complete output:

```bash
auval -v aumi OdSp Alts
```

Also report the exact Logic Pro version (Logic Pro > About Logic Pro) and whether Oddstep One and OddArp show the same blank-editor behavior. These details help distinguish AU validation/registration from a Logic-specific editor-rendering problem.

The next source change, if justified by these diagnostics, should be isolated on fix/plugin-host-loading-investigation, include a targeted regression test where possible, and be recorded in this Markdown file.


## User confirmation: all three AUs affected (2026-12-03)

The user confirmed that Oddstep, Oddstep One, and OddArp all exhibit the blank-editor symptom in Logic. This strongly prioritizes shared AU/editor infrastructure over plug-in-specific layout code. VST3/custom-folder investigation is paused at the user's request.

### Shared editor lifecycle inspected

In Oddstep/src/Oddstep.cpp, the shared plug-in constructor installs mMakeGraphicsFunc and mLayoutFunc under IPLUG_EDITOR. The layout callback returns immediately if g->NControls() is nonzero; otherwise it calls oddplug::ui::BuildUI(g, *this). Oddstep One compiles this shared source with ODD_SINGLE enabled, and OddArp reuses the shared UI controls/theme. The all-three symptom is therefore consistent with a shared editor lifecycle, graphics initialization, or host-view issue.

The existing AU GUI test creates the Cocoa view and hosts it in a basic NSWindow, then checks dimensions and a coarse pixel-brightness threshold. That test does not exercise Logic's exact hosting environment. Its screenshot demonstrates successful rendering in the test host, not guaranteed rendering in Logic.

### Scope decision

Per user request, this phase focuses exclusively on AU behavior in Logic. The custom Ableton VST3 folder and VST3 loading issue are deferred. No source changes have been made pending a host-side AU diagnostic.

### Next requested diagnostic

Run `auval -v aumi OdSp Alts` on the user's Mac and provide the full output, plus the Logic Pro version. Since all three AU editors fail, also test whether the AU windows are blank in a fresh Logic project, to rule out project-specific saved editor state.


## User AU validation result and host version (2026-12-03)

The user reports using the current Logic Pro release in major version 13. The exact minor/build number has not yet been supplied.

The user ran:

```text
auval -v aumi OdSp Alts
```

Result: **AU VALIDATION SUCCEEDED**.

Observed details:
- Audio Unit type/subtype/manufacturer: `aumi` / `OdSp` / `Alts`.
- AU name: Oddstep; component version 1.0.0.
- Component open and initialization tests pass.
- Required, recommended, and optional property checks pass.
- Cocoa UI discovery reports one available view, `Oddstep_View`, and that view passes the validator's custom-UI check.
- Published parameter metadata is present for all 11 parameters; parameter tests pass.
- The only reported warning is that the preset name is not retained in retrieved class data; class-info validation still passes. This warning is not presently linked to the blank editor symptom.

Interpretation: the AU is registered and its component and Cocoa UI factory are visible to Apple's validator. This does **not** test whether Logic 13 successfully embeds the returned Cocoa view or whether iPlug2's IGraphics controls render in Logic. The remaining investigation should focus on the host-specific editor attach/draw path rather than basic AU registration.

### Next discriminating check

Capture the macOS Console messages at the moment a blank editor is opened in Logic. In Console, select the Mac, start streaming, filter for `Logic Pro`, `Oddstep`, and `AUHostingService` (where available), then open one blank AU editor and copy any warnings/errors from that time. A screenshot of the blank Logic editor and confirmation whether the same occurs in a brand-new empty project would also help distinguish host view attachment from project-restored state.

No plug-in source changes have been made. Continue to keep all investigation changes on `fix/plugin-host-loading-investigation`; leave `oddstep` untouched.


## Fresh Logic project and MIDI FX clarification (2026-12-03)

The user tested Oddstep in a brand-new empty Logic project and confirmed that the editor remains blank. This makes project-specific saved editor state an unlikely explanation.

The user also clarified that Oddstep is inserted as a **MIDI effect** in Logic's MIDI FX slot, not as an instrument. This is the intended plug-in role and matches the source configuration and AU component type:
- AU type `aumi` (MIDI effect)
- zero audio input/output channels
- MIDI input and output enabled

Do not change the AU to an instrument or add audio buses as a workaround; that would alter the product's intended MIDI-effect behavior.

### Updated diagnosis

The current evidence now rules down several basic causes:
- AU registration/component validation succeeds.
- The AU Cocoa UI class is discoverable by Apple's validator.
- The symptom reproduces in a fresh Logic project.
- All three plug-ins share the symptom and shared editor/UI infrastructure.

The leading area to investigate is Logic's hosting of the shared AU Cocoa editor view / iPlug2 IGraphics lifecycle. The validator's custom-UI check alone does not establish that Logic embeds and draws the view successfully.

### Next evidence to collect

Capture Console messages while reproducing the issue with Oddstep in Logic's MIDI FX slot. Filter for `Logic Pro`, `Oddstep`, and `AUHostingService` if present; include errors/warnings around the moment the editor window opens. Also capture the exact Logic 13 minor/build version from Logic Pro > About Logic Pro.

No source code has been changed. Continue work only on `fix/plugin-host-loading-investigation`; keep the original `oddstep` branch untouched.
