# How the LXR-02 firmware runs inside FMDrum81

FMDrum81's sound engine and sequencer are the Erica Synths LXR-02 firmware
(<https://github.com/erica-synths/lxr-desktop-app>, commit
`5de79e03baeaab386f084df0f6497f79756ac4f0`, GPL-3.0-only), compiled for macOS
instead of the STM32F765. The firmware's own code does the sound, the
sequencing, the kit morphing and the kit file format; FMDrum81 adds a desktop
host around it.

`firmware/` is the upstream `Core/` folder. Hardware-only files that are not
compiled (start-up code, interrupt handlers, flash and SD-card drivers, the
pot/button/LED drivers) were left out or are not built. Every change to an
upstream file is inside `#ifdef FMD_DESKTOP`, so the file still builds for the
hardware unchanged, and each changed file starts with a "MODIFIED for
FMDrum81" line.

## What replaces the hardware (`port/`)

| Hardware | Desktop replacement |
|---|---|
| STM32 HAL, CMSIS | `port/include/stm32f7xx_hal.h` - types and no-op stubs |
| Cortex-M DSP instructions (`__QADD16`, `__QSUB16`, `__SSAT`, `__PKHBT`, `__CLZ`) | `port/include/fmd_arm_intrinsics.h` - bit-exact C versions |
| SD card (FatFs) | `port/src/fmd_ff.c` - the FatFs calls used, mapped to normal files |
| Hardware RNG | xorshift generator (`port/src/fmd_hw.c`) |
| 4 kHz system tick (TIM14) and sample-block timer | `port/src/fmd_engine.c` advances the tick from the sample count: 4000 ticks per 44140 samples |
| Output jack switches | `setAuxAvailable()`: the hardware's second stereo out (St2, L2, R2) folds onto the main pair, exactly as when no cable is plugged in; the plugin's extra outputs are mono voice outputs instead |
| Faders | fixed at full; the kit volume parameter is the channel level |
| LCD, LEDs, buttons, encoder, trigger jacks, UART/USB MIDI | stubs; MIDI out from the sequencer is collected and passed to the host |

The engine runs at the firmware's real rate, 44 140 Hz, in 64-sample blocks,
and the plugin resamples to the host rate with a windowed-sinc filter.

## Changes inside upstream files

| File | Change | Why |
|---|---|---|
| `Oscillator.c` | noise oscillator computes the signed-overflow flag of its phase add | the firmware reads the CPU's V flag, which does not exist in C |
| `wavetable.c/.h` | wavetables get one extra row (a copy of the last) | interpolation reads one sample past a row; on the STM32 that is the next row |
| `FxRamBuffer.c/.h` | effect buffer has room up to index 0xC0FF | switching the delay between mono and ping-pong indexes past the buffer for one sample |
| `Distortion.c` | returns the last table entry at full scale | the lookup reads one entry past its table at input 1.0 (the result is the same) |
| `modulationNode.c` | skips a modulation target with no parameter | address 0 is readable on the STM32, not on a desktop |
| `sequencer.c`, `EuklidGenerator.c` | `x % 0` returns `x` | the Cortex-M7 divide gives 0 for /0, so the remainder is x; x86 would crash |
| `sequencer.c` | per-track play direction (forward, reverse, ping-pong, random) and per-step ratchet chance | FMDrum81 additions; the defaults (forward, 100 %) behave exactly like the hardware |
| `sequencer.c` | `fmd_seq_locate()`, `fmd_seq_clockNow()` | start or jump to any song position when following a DAW (the firmware ignores MIDI song position) |
| `sequencer.c` | no step is played while the step index is -1 (just after a restart) | the hardware reads before the step array there |
| `clockSync.c` | `fmd_sync_prefill()` primes the clock tempo estimate | shuffle and ratchet timing are right from the first clock |
| `mixer.c` | hands each voice block to `port/src/fmd_fxbuses.c` first; runs the four buses instead of `FxBus_process()` | FMDrum81 additions: FX2-FX4, Send/Insert per bus, one send per voice, direct voice outputs. A voice set to FX1 in Insert mode produces bit-identical output to the firmware's bus (checked against the previous engine) |
| `FxRamBuffer.c/.h` | `FX_BUFFER` points at the delay memory of the bus being processed | each of the four buses and the master effect has its own delay memory |
| `MenuText.h` | the voice output list gains FX2, FX3, FX4 and Dir (FX is shown as FX1) | the extra destinations; hardware kits (values 0-6) load unchanged |
| `menu.c`, `presetManager.c` | include a bridge file at the end | lets the plugin set parameters the way the knobs do and import/export single kit files, using the files' static functions |

## FMDrum81 parameters beyond the firmware's

`port/include/fmd_xparams.h` numbers FX2-FX4 (the same 11 controls as FX1), the
four bus modes, the six voice sends, the master effect and the master volume
from 320 on, after the firmware's own
parameters. They are saved with the project (state section `XPAR`), not in kits,
and cannot be parameter-locked or morphed; FX1 keeps all of that.

## Several instances

The firmware keeps all its state in global variables. `tools/build_engines.py`
compiles it once and links 16 private copies, each exporting only one table of
functions (`fmd_api_<n>`); every plugin instance claims a free copy. A 17th
instance in one host shows a message instead of a panel.

## Rebuilding the generated layout

`src/generated/Layout.h` (the editor layout and the list of automatable
parameters) is generated from the firmware's menu table:

    python3 engine/tools/gen_layout.py
