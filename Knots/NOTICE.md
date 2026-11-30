# Knots - copyright, licence and trademark notice

Knots is free software under the **MIT licence**; the text is in [LICENSE](LICENSE). It comes with no warranty.

## Who wrote what

- **Oscillator sound engine** (`engine/braids`, `engine/stmlib`): Copyright 2012-2020 Emilie Gillet, MIT licence,
  from <https://github.com/pichenettes/eurorack> (commit `f4cfa7697095a28d292bff758beb51deb49b5a86`).
  Full notice: [engine/LICENSE](engine/LICENSE). The few small safety fixes made for Knots are listed in
  [engine/engine-changes.diff](engine/engine-changes.diff). `tools/glyphs.py` (the display's characters and codes)
  is generated from the same source.
- **Engine interface and sample-rate converter** (`engine/mpc`): Copyright (c) 2026 sd88me, MIT licence, from
  <https://github.com/open-mpc/mpc-vst-plugins> (commit `186718df51cddce58b607988171bd2dce3bb2ae5`).
  Full notice: [engine/mpc/LICENSE](engine/mpc/LICENSE).
- **Knots** (voices, envelope and pitch handling around the oscillator, attenuverters, LFOs, MIDI playing, this
  plug-in and its user interface): Copyright (c) 2026 alittlesound, MIT licence. It is the Mac version of Knots for
  MPC (<https://github.com/alittlesound/akaiplugins>); see [engine/PORTING.md](engine/PORTING.md).

## Not official, not affiliated

Knots is an independent project, inspired by an open-source Eurorack oscillator module. It is not made, approved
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
