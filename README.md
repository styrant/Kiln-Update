# Kiln

*a saturator for the in-between hour.* · by **Velvet Ripple**

![Kiln](docs/kiln_ui.png)

Kiln is a five-circuit analog saturator (Audio Unit + VST3) for macOS and Windows. It was designed
by studying how Soundtoys Decapitator behaves, from its manual, the hardware its styles are
modelled on and published bench measurements, then rebuilding that behaviour from circuit models
fitted to those numbers. **[DESIGN.md](DESIGN.md)** explains why each circuit sounds the way it
does and how close Kiln gets.

## Install

**Prebuilt (Releases page):**
- **Mac:** unzip `Kiln-macOS-AU.zip` into `~/Library/Audio/Plug-Ins/Components` (and/or the VST3 zip
  into `~/Library/Audio/Plug-Ins/VST3`). The builds aren't notarized, so clear the download flag once:
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Kiln.component`
- **Windows:** unzip `Kiln-Windows-VST3.zip` and copy `Kiln.vst3` into `C:\Program Files\Common Files\VST3`.

**From source (Mac):** with Apple's free Command Line Tools installed, run `./build_mac.sh`. It
builds the AU, VST3 and a standalone app, installs them, and runs Apple's `auval` check.
In Logic: **Audio FX > Audio Units > Velvet Ripple > Kiln**.

**From source (Windows / Linux):**
`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Using it

The interface is drawn as a piece of studio hardware: bakelite knobs with brass caps on a screen-printed scale, latching push buttons with jewel lamps, piano-key circuit selectors, screens and a VU meter behind glass in screwed bezels. All of it is rendered in code (`source/ui/VRDepth.h`), so it stays sharp at any size and ships no image files.

| Part | What it shows / does |
|---|---|
| **01 · Shape** | The frequency curve of the filters. Drag the handles: **low cut** and **tone** act *before* the circuit (they change what distorts), **high cut** acts *after* it (it tames fizz). Double-click a handle to reset. **Bump** adds a tape-style head bump at the low cut; **Steep** makes the high cut 30 dB/oct |
| **02 · Drive** | How hard the circuit is pushed. The ripples widen as it heats up and breathe with the signal. **Slam** adds 20 dB |
| **03 · Out** | The scope runs a sine through the circuit at your settings: the honey line is the result, the faint line its fundamental, the bars the harmonics it adds (even in honey, odd in bone). The **heat** needle shows how far past its clip rail the circuit is being driven |
| **Mix / Output / Auto** | Parallel blend (time-aligned, so no phasing), output level, and loudness-matched gain compensation |
| **Circuits** | **Tape** (Ampex 350: pentodes into a single-ended output with feedback; smooth, odd) · **Desk** (EMI TG: silicon class A; weight, air) · **Germanium** (Neve 1057: germanium class A into a gapped transformer; thick, dark) · **Triode** (Culture Vulture T; even, punchy) · **Pentode** (Culture Vulture P1; hot, breaks up) |
| **Oversampling** | 1x / 2x / 4x / 8x. 8x is the default: about 2% of one CPU core, 62 samples of latency |
| **04 · Character** | How much of a real, individual unit you hear (below). The tag shows which unit this instance is; click it to swap for another off the shelf. **Mains** sets the hum to 60 Hz or 50 Hz |

### Character

No two pieces of analog gear are the same, and the differences are part of how they sound. At 0 (**Pristine**, the default) Kiln is the fitted reference, with every part at its nominal value. Turning **Character** up brings in the imperfections of one physical box:

| Imperfection | How it's modelled | At 100% |
|---|---|---|
| Part tolerances | Every component that sets the sound is drawn from a tolerance (drive, bias point, clip rails, filter corners, conduction threshold, output level) separately for each channel, seeded by the unit's serial number | about 0.35 dB drive, 5% capacitor and 3% headroom spread per channel |
| Output-stage imbalance | The symmetric output stage (Pentode) is mismatched, so some even harmonics leak through | 8% imbalance |
| Thermal drift | The bias point and gain wander slowly (an Ornstein-Uhlenbeck walk with a 6 s time constant, partly shared between channels as in one warm box) | about 0.1 dB of slow level movement, plus shifting harmonic balance |
| Supply sag | Current follows the drive; the rails droop over ~30 ms and recover over ~300 ms, so transients get through before the squash, and the droop ripples at twice the mains frequency | up to 10% on the valve circuits, 2% on the regulated console |
| Hiss | White plus 1/f noise at the gain stage, and input-stage noise that rises with drive | -76 dBFS (tape) to -92 dBFS (console) |
| Hum | Mains fundamental, second harmonic and rectifier buzz, with this unit's own phase and mix | -90 dBFS (triode) to -104 dBFS (console) |
| Crosstalk | Capacitive bleed between channels, rising 6 dB/oct above 1.5 kHz | -58 dB |

Each new instance is a different unit; the serial number is saved with the session, so a mix always recalls the same box. `tools/character_test.cpp` measures all of the above.

## Project layout

```
source/dsp/KilnDSP.h        the engine: filters, oversampler, circuit blocks, signal flow (no JUCE dependency)
source/dsp/KilnStyles.h     fitted parameters for the five circuits + Auto tables (generated)
source/ui/                  the interface: theme, controls, ripple field, shape display, scope, meter
source/Plugin*.cpp/h        JUCE wrapper: parameters, state, latency, layout
resources/fonts/            the four Velvet Ripple typefaces (SIL OFL 1.1)
tools/                      Python measurement + fitting suite (drives the exact C++ engine via ctypes)
build_mac.sh                one-command macOS build and install
```

Validated with pluginval at strictness level 10 (all test groups, including the editor).

## What 1.3 corrected

Version 1.3 went back to the hardware each circuit is modelled on: service notes, manuals, circuit descriptions and published measurements. Several cores turned out to be built on the wrong topology:

| Circuit | Before | Now, per the sources |
|---|---|---|
| **Tape** | Solid-state soft clipper, push-pull output and tape record-EQ emphasis | The Ampex 350 runs 12SJ7 pentodes into a single-ended output with resistor feedback, and its preamp path has no record EQ. Kiln now uses a pentode valve law, global feedback, and no push-pull or emphasis. Its Drive 0 response matches a measured 350 |
| **Desk** | Valve law (Child's 3/2) | The EMI TG is built from BC109 silicon transistors: now a bipolar transistor law, solved exactly |
| **Germanium** | Generic soft clipper | The 1057's germanium class-A stages into Neve's gapped LO1166: now the bipolar law with germanium leakage |
| **Triode** | Treble shelf past the hardware spec | Within the Culture Vulture's ±1.75 dB from 50 Hz to 15 kHz |
| **Pentode** | Push-pull-style limiter | The Culture Vulture's output is a single 5963 valve; now a gentle symmetric limiter standing for it |

Each core was then refitted to the same bench targets, so the THD curves and harmonic balance stay where they were. One difference is audible: Tape squashes drum transients less (7.3 dB against the reference plugin's 11.6 dB), because the 350's feedback resistor keeps passing transients once the valve clips. `tools/topology_test.py` checks every hardware fact above. [DESIGN.md](DESIGN.md) has the full sources.

Also new: at Character 0 each circuit's curve (and Tape's whole feedback loop) is tabulated once when the plugin loads. All five circuits now use 3.8 to 5.1% of one core at 8x on the test machine, against 3.6 to 7.6% for 1.2.

## Credits

- Design, sound direction and the Velvet Ripple identity: **Vrishabh Gupta** ([velvetripple.art](https://velvetripple.art))
- Circuit research, DSP, fitting and code written with **Claude** (Anthropic) as a collaborator
- Typefaces: Gloock, Boldonse, Instrument Sans and Geist Mono, under the SIL Open Font License 1.1 (licences in `resources/fonts/`)
- Built on [JUCE 8](https://juce.com)

## Licence

Copyright (C) 2026 Vrishabh Gupta (Velvet Ripple).

Kiln is free software: you can redistribute it and/or modify it under the terms of the GNU Affero
General Public License as published by the Free Software Foundation, version 3 or (at your option)
any later version. It is distributed WITHOUT ANY WARRANTY; see [LICENSE](LICENSE) for details.

*Soundtoys and Decapitator are trademarks of Soundtoys, Inc. Ampex, Neve, EMI, Chandler Limited and
Thermionic Culture (Culture Vulture) are trademarks of their respective owners. They're named only
to describe what Kiln was studied against and modelled on; Kiln is an independent project, not
affiliated with or endorsed by any of them.*

<sub>VR · KILN · MMXXVI</sub>
