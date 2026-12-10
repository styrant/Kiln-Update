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
- **Windows:** run `Kiln-<version>-Windows-Setup.exe`. It installs the VST3 into
  `C:\Program Files\Common Files\VST3` and, optionally, the standalone app.

**Windows installer from source:** with Visual Studio (or Build Tools) and Inno Setup 6 installed, run
`powershell -ExecutionPolicy Bypass -File packaging\windowsuild_installer.ps1`
(add `-JucePath <path>` to build against a local JUCE checkout). The installer lands in `dist\`.

**From source (Mac):** with Apple's free Command Line Tools installed, run `./build_mac.sh`. It
builds the AU, VST3 and a standalone app, installs them, and runs Apple's `auval` check.
In Logic: **Audio FX > Audio Units > Velvet Ripple > Kiln**.

**From source (Windows / Linux):**
`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`

## Using it

| Part | What it shows / does |
|---|---|
| **In** (left strip) | **Input** trims the level going into everything else; the meter above it shows that level in dBFS with a peak hold: L/R, or M/S while the stereo mode is M/S |
| **Shape** | Two EQs, each with low cut, tone (tilt) and high cut, set independently. The **pre EQ** sits *before* the circuit, so it changes what distorts. The **post EQ** sits *after* it and shapes the result. Drag the handles on the curve or use the knobs below; double-click a handle to type a value, Alt-click to reset it. Low cut all the way down and high cut all the way up are off. **Bump** adds a tape-style head bump at that EQ's low cut; **Steep** makes its high cut 30 dB/oct |
| **PRE / POST** | Chooses which EQ the Shape curve and knobs edit. Both are always active; the other one shows as a dashed curve. The default is the original Kiln voicing: low cut and tone in the pre EQ, high cut in the post EQ. Sessions saved with the old PRE / SPLIT / POST switch open with the same sound |
| **LINK** | One EQ instead of two, placed like the original Kiln: **PRE** (it all shapes what distorts), **SPLIT** (low cut and tone before, high cut after) or **POST** (the circuit sees the raw signal and the EQ shapes the result). The linked EQ uses the pre EQ's low cut, tone and bump and the post EQ's high cut and steep; the other controls keep their values for when you unlink. Switching Link or the placement is click-free (a few-ms dip) |
| **Drive** | How hard the circuit is pushed. The ripples widen as it heats up and breathe with the signal. **Slam** adds 20 dB |
| **Mix** | The scope runs a sine through the circuit at your settings: the honey line is the result, the faint line its fundamental, the bars the harmonics it adds (even in honey, odd in bone) |
| **Mix / Output / Auto** | **Output** sits in the right strip under the output meter (L/R, or M/S in M/S mode; click to clear the peak hold). Parallel blend (time-aligned, so no phasing), the final output level (after the mix, so it works at any Mix setting), and loudness-matched gain compensation on the processed signal |
| **Circuits** | **Tape** (valve tape preamp: smooth, odd) · **Desk** (console channel: weight, air) · **Germanium** (thick, dark) · **Triode** (even, punchy) · **Pentode** (hot, bright). Hover a circuit for a description |
| **Delta** | Hear only what Kiln adds or takes away: the output minus the time-aligned input. With **Auto** on you hear the colour without the level change |
| **Knobs** | Drag up/down; hold **Shift** for fine adjustment; **Double-click** or **Ctrl-click** to type a value ("4.5k", "-3 dB", "dark 30"), then Enter or click anywhere else to set it (Escape cancels); **Alt-click** to reset. **Right-click** any control for your DAW's own menu for that parameter (in FL Studio: Create automation clip, Link to controller), plus Type value on knobs, the EQ curve handles and the Focus bar (which also take Ctrl-click) |
| **Window size** | Drag the grip in the bottom-right corner to scale the whole interface (60%–200%, aspect locked). The size is saved with the session |
| **Settings** (gear, bottom left) | **Oversampling** 1x / 2x / 4x / 8x. 8x is the default: about 2% of one CPU core, 62 samples of latency. **Stereo**: **L/R** (left and right each through the circuit) or **M/S** (mid and side each through the circuit). **Focus** shares the circuit between the two halves: centred, both are fully processed; drag toward one end and the other half fades to clean (time-aligned), so all the way to M is mid-only and all the way to S side-only. Double-click to centre. On a mono track, M/S follows the mid. The current choices show next to the gear. **Tooltips** on/off, remembered for every Kiln |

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
