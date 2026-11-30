# Alloy - copyright, licence and trademark notice

Alloy is free software under the **MIT licence**; the text is in [LICENSE](LICENSE). It comes with no warranty.

## Who wrote what

- **Modal synthesis engine** (`engine/elements`, `engine/stmlib`): Copyright 2012-2020 Emilie Gillet, MIT licence,
  from <https://github.com/pichenettes/eurorack>, the same copy Alloy for MPC uses. Full notice:
  [engine/LICENSE](engine/LICENSE). The small fixes (one from the MPC version, one for Intel Macs) are in [engine/engine-changes.diff](engine/engine-changes.diff).
  `stmlib/utils/murmurhash3.h` is Austin Appleby's MurmurHash3 (public domain); `stmlib/utils/crc32.h` is by Gary S.
  Brown (1986), free to use without restriction.
- **Engine interface and sample-rate converter** (`engine/mpc`): Copyright (c) 2026 sd88me, MIT licence, from
  <https://github.com/open-mpc/mpc-vst-plugins> (commit `186718df51cddce58b607988171bd2dce3bb2ae5`).
  Full notice: [engine/mpc/LICENSE](engine/mpc/LICENSE).
- **Alloy** (knobs, attenuverters, LFOs, MIDI playing, PLAY and HOLD around the module's voice, this plug-in and
  its user interface): Copyright (c) 2026 alittlesound, MIT licence. It is the Mac version of Alloy for
  MPC (<https://github.com/alittlesound/akaiplugins>); see [engine/PORTING.md](engine/PORTING.md).

## Not official, not affiliated

Alloy is an independent project, inspired by an open-source Eurorack modal synthesis module. It is not made, approved
or supported by the module's makers, and its panel is its own design.

## Third-party components in the plug-in

| Component | Licence | Text |
|---|---|---|
| iPlug2 (plug-in framework) | zlib-style | [licenses/iPlug2-LICENSE.txt](licenses/iPlug2-LICENSE.txt) |
| Steinberg VST 3 SDK | MIT | [licenses/VST3_SDK-LICENSE.txt](licenses/VST3_SDK-LICENSE.txt) |
| CLAP | MIT | [licenses/CLAP-LICENSE.txt](licenses/CLAP-LICENSE.txt) |
| NanoVG (drawing) | zlib | [licenses/NanoVG-LICENSE.txt](licenses/NanoVG-LICENSE.txt) |
| Titillium Web font | SIL Open Font License 1.1 | [licenses/TitilliumWeb-OFL.txt](licenses/TitilliumWeb-OFL.txt) |

VST is a trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.
