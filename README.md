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

| Part | What it shows / does |
|---|---|
| **01 · Shape** | The frequency curve of the filters. Drag the handles: **low cut** and **tone** act *before* the circuit (they change what distorts), **high cut** acts *after* it (it tames fizz). Double-click a handle to reset. **Bump** adds a tape-style head bump at the low cut; **Steep** makes the high cut 30 dB/oct |
| **02 · Drive** | How hard the circuit is pushed. The ripples widen as it heats up and breathe with the signal. **Slam** adds 20 dB |
| **03 · Out** | The scope runs a sine through the circuit at your settings: the honey line is the result, the faint line its fundamental, the bars the harmonics it adds (even in honey, odd in bone). The **heat** needle shows how far past its clip rail the circuit is being driven |
| **Mix / Output / Auto** | Parallel blend (time-aligned, so no phasing), output level, and loudness-matched gain compensation |
| **Circuits** | **Tape** (valve tape preamp: smooth, odd) · **Desk** (console channel: weight, air) · **Germanium** (thick, dark) · **Triode** (even, punchy) · **Pentode** (hot, bright) |
| **Oversampling** | 1x / 2x / 4x / 8x. 8x is the default: about 2% of one CPU core, 62 samples of latency |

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
