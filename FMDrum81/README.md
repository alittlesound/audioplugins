# FMDrum81

A drum machine plug-in for macOS (VST3, Audio Unit, CLAP), built on the
open-source **LXR-02 firmware by Erica Synths**. The firmware's own sound engine
and sequencer run inside the plug-in, so the voices, effects and sequencer behave
like the hardware's. FMDrum81 adds a full-size panel with no menu diving,
randomizers, per-lane play direction, ratchet chance, and MIDI export.

FMDrum81 is not made or endorsed by Erica Synths (see [NOTICE.md](NOTICE.md)).

## What's in it

- **Six voices**: three FM/virtual-analog drums, snare/clap, cymbal and hi-hat
  (closed and open), each with oscillator, FM, transient sample, filter, amp and
  pitch envelopes, LFO, velocity modulation, drive and bit reduction - every
  parameter on screen at once for the selected voice.
- **Four FX buses** (FX1 is the hardware's bus, FX2-FX4 are FMDrum81 additions):
  distortion, ring modulator, compressor or delay on each, used as an insert
  (voices whose Out is set to the bus go through it) or a send (each voice has a
  Send level and bus, and the bus returns only the effect).
- **Master channel**: an insert-only effect (any of the four) on the whole main
  mix, then a master fader with a stereo meter. Direct voice outputs and Aux are
  not affected.
- **Sequencer**: 7 tracks x 64 steps x 64 patterns, all 64 steps visible. Per step:
  velocity, note, probability, ratchet (x2-x8), micro-timing shift and two
  parameter locks. Per track: length, Euclidean generator, rotation. Shuffle,
  roll, kit morphing, pattern chaining and song mode.
- **FMDrum81 additions**: per-lane direction (forward, reverse, ping-pong,
  random); ratchet chance per step; sound randomizers per parameter group, per
  voice and for everything, with an amount control and undo; beat randomizers per
  track and for the whole pattern.
- **DAW integration**: follows the host's tempo, transport, song position and
  loops ("Run with DAW" can switch this off and leave the voices to MIDI notes);
  every sound parameter can be automated; MIDI notes play the voices (kick 36,
  snare 38, toms 45/48, cymbal 49, closed hat 42, open hat 46 by default);
  8 outputs: main stereo plus a mono output for each voice whose Out is set
  to "Dir" (such a voice skips the FX buses, its send and the master; if the host
  does not connect its output it plays on the main pair); Export MIDI and drag-and-drop
  of the current pattern as a MIDI clip.
- **LXR-02 kit files** (.SND) can be imported and exported.
- Window size 50/100/150/200 %. Up to 16 instances in one project.

## Install

Download `FMDrum81-mac.zip` from the releases and follow `INSTALL-mac.txt`. The
download is not notarized by Apple, so you clear the quarantine flag once with
the `xattr` command given there.

## Build it yourself

On a Mac with the Xcode Command Line Tools, CMake and Ninja:

    ./build-mac.sh

This fetches iPlug2 and the plug-in SDKs, builds universal (Apple Silicon + Intel)
VST3, AU and CLAP plug-ins, signs them ad hoc, installs them in
`~/Library/Audio/Plug-Ins`, and checks the Audio Unit with Apple's `auval`.
Plug-ins you build yourself are not quarantined, so they load without any
Gatekeeper prompt. To sign with an Apple Developer ID later:
`CODESIGN_IDENTITY="Developer ID Application: ..." ./build-mac.sh`.

## Layout of the source

| Folder | Contents |
|---|---|
| `engine/firmware` | the LXR-02 firmware (`Core/` of the upstream repository), lightly patched |
| `engine/port` | what replaces the hardware; see [engine/PORTING.md](engine/PORTING.md) |
| `engine/tools` | builds the 16 engine copies; generates the editor layout |
| `src` | the plug-in: engine host (resampling, DAW sync), randomizers, MIDI export |
| `src/ui` | the panel |
| `tests` | timing, loop, state and multi-instance tests |

## Licence

GPL-3.0-only, like the firmware it is based on. See [LICENSE](LICENSE) and
[NOTICE.md](NOTICE.md).
