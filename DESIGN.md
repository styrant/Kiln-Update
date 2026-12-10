# Why Decapitator sounds the way it does, and how Kiln recreates it

*Kiln is a Velvet Ripple project by Vrishabh Gupta.*

Kiln is an original plugin built by studying Soundtoys Decapitator from the outside: its manual, the
hardware each style is modelled on, and a published set of bench measurements of Decapitator 5.5.5.
No Soundtoys code, binaries or artwork were used or looked at; the sound is rebuilt from circuit
behaviour and fitted to measured numbers.

## The short answer

Decapitator is not one distortion curve with five presets. Five mechanisms give it its character,
and every one of them shows up in the measurements:

| # | Mechanism | What you hear | Evidence |
|---|---|---|---|
| 1 | **Shaping before the circuit, filtering after** | Tone, Low Cut and Thump change *which* frequencies distort; High Cut only tames fizz | Manual: Tone, Low Cut and Thump sit before saturation, High Cut after |
| 2 | **A different gain-stage law per style** | Even-leaning (warm, thick) versus odd-leaning (edgy, compressed) | At Drive 5, DESK, TRIODE and PENTODE lead with the 2nd harmonic; TAPE and GERM lead with the 3rd |
| 3 | **A coupling-cap clamp (dynamic bias)** | Distortion that "breathes" with the signal; transients punch through on valve styles | THD of 57-65% at full drive is impossible for a fixed curve (a hard-clipped sine tops out at 48%); it needs the clipping to go lopsided as level rises |
| 4 | **Feedback round the clipper** | TAPE's "ultra smooth" drive that stops getting harsher | TAPE's THD freezes at about 35% from Drive 7.5 to 10. The Ampex 350 runs its single-ended output with resistor feedback, and once the valve clips the feedback resistor still carries the input through, so the waveform never fully squares off |
| 5 | **Fixed linear voicing per style** | Colour even at Drive 0 | DESK +2.6 dB and TRIODE +1.9 dB at 16 kHz, GERM -2.6 dB, PENTODE -6.6 dB at 20 Hz |

The rest of this document explains each style, then shows how close Kiln gets.

## Signal flow

```
in ──┬──────────────────────────────────────────────────────────── dry, latency matched ──┐
     └─ Low Cut (+Bump) ─ Tone tilt ─ Drive (+Slam) ─ ↑8x ─ CIRCUIT ─ ↓8x ─ DC ─ High Cut ─ Output ─ Mix ─ out
        ╰──────── before the circuit ──────────╯        ╰ oversampled ╯        ╰─ after ─╯
```

`CIRCUIT` is one of five style cores built from the same blocks, in this order:

1. **Emphasis pair**: a high shelf before the circuit and its inverse after. No style uses it since 1.3: the Ampex 350's preamp path has no record EQ.
2. **Transformer core**: flux is the integral of voltage, so bass builds more flux than treble at the same level. When the flux saturates, bass peaks get pulled down and grow low harmonics (DESK, GERM, TAPE's output transformer).
3. **Coupling-cap clamp**: when the grid (or base) conducts on positive peaks, it charges the coupling capacitor and shifts the operating point; the charge leaks away over tens of milliseconds (DESK, TRIODE, PENTODE).
4. **Gain stage**, with the device law of the part in the original:
   - **Valve** (TAPE, TRIODE, PENTODE): Child's 3/2-power current above a soft cutoff, grid conduction limiting the positive swing, and a current ceiling for a pentode's plate knee.
   - **Bipolar transistor** (DESK, GERM): the Ebers-Moll diode law with emitter degeneration, `u = Vt ln(i) + Re (i - 1)`, solved exactly with the Lambert W function. It is exponential towards cutoff, near-linear once the emitter resistor dominates, then the collector bottoms out against the supply.
5. **Global feedback** (TAPE): `y = S(G (x - B y))` with closed-loop gain 1, solved per sample by Newton's method. At CHARACTER 0 the solved curve is tabulated once.
6. **Symmetric output stage**: a gentle symmetric limiter for the Culture Vulture's 5963 output valve (a little PENTODE).
7. **Voicing**: fixed shelves and filters that set the Drive 0 response.

Everything except the voicing is normalised to unity small-signal gain, so the core only adds
distortion, dynamics and colour; Drive itself is the level control, as on the original.

## The five styles

### TAPE (A: Ampex 350 tape preamp)
The Ampex 350's audio chassis runs on octal **12SJ7 pentodes** (Mix and GroupDIY both name them; the 351 that followed changed to 12AX7 and 12AT7). Mic-preamp conversions run two 12SJ7s into a **6F6 output pentode**, through large input and output transformers. The output section is **single-ended, with ordinary negative feedback through a resistor**. The record EQ sits in the stage that drives the head, not in the line path engineers use as a preamp. Kiln follows that:
- a valve law with a pentode's plate knee
- global feedback round it
- transformer saturation
- no push-pull stage and no emphasis

Decapitator calls it "ultra smooth", and the measurements show why: THD rises to about 35% and stops moving from Drive 7.5 to 10. A clipped sine heads for a square wave (48% THD). It stops short because, past clipping, the feedback resistor still passes the input to the output, so the waveform never fully squares off. The treble rise at Drive 0 matches a measured, serviced 350: +1 dB at 10 kHz and +2.7 dB at 20 kHz, from the input transformer's secondary.

### DESK (E: Chandler/EMI TG channel)
The EMI TG12345's amplifiers are built from **BC109 silicon transistors** on ±20 V rails. Chandler's TG channel uses a two-transistor mic amp (BC184 and BC214) into a four-transistor output stage, transformer coupled. Kiln uses the bipolar-transistor law: single-ended class A gives the 2nd-harmonic lead and the transformer gives the "beefy lows". The voicing gives the airy top (+2.6 dB at 16 kHz). Its full-drive THD of 57% needs the clamp: drive into cutoff charges the coupling capacitor, and the clipping turns lopsided.

### GERM (N: Neve 1057 germanium channel)
The 1057 is one of six early Neve modules built with germanium transistors (1053, 1055, 1057, 1058, 1060 and 1061). Its mic amplifier is the **B100 card**, with OC44, NKT216 or AC107 PNP germanium transistors. A germanium OC36 drives the output into Neve's **gapped LO1166 transformer**, gapped because it carries the DC of a single-ended class-A stage. The EQ cards in between (B105) are silicon.

Kiln uses the bipolar law plus germanium's collector leakage, a small linear path that keeps it from ever squaring off. The measured character is odd-leaning with real even content (H3 6.4 dB above H2) and a THD ceiling of 41%, below a square wave. At low drive it leads with the 2nd harmonic, as a single-ended class-A stage should.

### TRIODE (T: Thermionic Culture Vulture, triode mode)
The Culture Vulture's signal path is an **EF86 input**, the **6AS6 distortion valve** and a **5963 (12AU7-type) output** (Thermionic Culture manual). In T the 6AS6 is configured as a triode. Child's 3/2-power law means the stage *expands* on one half of the waveform before it clips, which is where the strong 2nd harmonic comes from (H2 6.3 dB above H3 at Drive 5). Grid conduction charges the coupling cap on heavy peaks and slides the bias toward cutoff. That pushes THD past 60% at full drive. The hardware is specified flat within ±1.75 dB from 50 Hz to 15 kHz, so Kiln's top-end lift stops just inside that (+1.7 dB at 15 kHz, +1.7 dB at 16 kHz against Decapitator's measured +1.9).

### PENTODE (P: Culture Vulture, pentode mode)
The 6AS6 as a pentode (the manual's P1): much more gain and a sharp plate knee. The manual says P1 "will simulate analogue tape distortion at about 0.4mA". The measurements show it still *leads with even harmonics* at Drive 5, because single-ended stages are asymmetric. The odd, aggressive character arrives as you drive harder and the plate knee comes in, softened by the 5963 output stage. Small coupling caps give it thin lows (-6.6 dB at 20 Hz).

### What 1.3 corrected
Version 1.0 to 1.2 got some of the hardware wrong. 1.3 rebuilt each core on the right topology and refitted it to the same bench targets.

| Style | Before 1.3 | 1.3, per the sources |
|---|---|---|
| TAPE | Solid-state soft clipper, push-pull output, tape record-EQ emphasis; described as 12AX7 | 12SJ7/6F6 pentode law, single-ended, resistor feedback, no emphasis |
| DESK | Valve law (Child's 3/2) for a transistor desk | Bipolar transistor law (BC109 silicon) |
| GERM | Generic soft clipper | Bipolar law with germanium leakage, single-ended class A into a gapped transformer |
| TRIODE | +2.25 dB shelf, past the hardware's ±1.75 dB spec | +2.0 dB shelf, within spec to 15 kHz |
| PENTODE | Push-pull-style limiter | Symmetric limiter standing for the 5963 output valve |

`tools/topology_test.py` checks each of these against the documents.

## How close Kiln gets

All numbers use a 1 kHz sine at -18 dBFS and 48 kHz, matching the published test.
Drum squash is the peak-to-loudness reduction on a drum loop at Drive 10 with Auto on (published
loop: dry PLR 18.7 dB; Kiln's synthetic loop: 18.0 dB).

| Style | Measure | Decapitator (published) | Kiln |
|---|---|---|---|
| TAPE | THD at Drive 7.5 / 10 | 35.3% / 35.4% | 37.4% / 39.0% |
| | Leading harmonic, Drive 5 | odd | odd (H3 -14.9 dB, H2 -28.6 dB) |
| | Drum squash | 11.6 dB | 7.3 dB |
| DESK | THD at Drive 5 / 10 | 28% / 57% | 28.0% / 57.0% |
| | Leading harmonic, Drive 5 | even | even (H2 -12.8 dB, H3 -17.2 dB) |
| | Drum squash | about 9 dB | 8.0 dB |
| GERM | THD at Drive 10 | 41% | 38.1% |
| | H3 minus H2, Drive 5 | +6.4 dB | +6.3 dB |
| | Drum squash | about 9 dB | 10.7 dB |
| TRIODE | THD at Drive 10 | 57-65% | 63.1% |
| | H2 minus H3, Drive 5 | +6.3 dB | +6.3 dB |
| | Drum squash | 6.8 dB | 6.8 dB |
| PENTODE | THD at Drive 10 | 57-65% | 61.7% |
| | Leading harmonic, Drive 5 | even | even (H2 -15.5 dB, H3 -17.5 dB) |
| | Drum squash | 8 dB | 8.0 dB |
| Voicing, Drive 0 | DESK / TRIODE at 16 kHz | +2.6 / +1.9 dB | +2.6 / +1.7 dB |
| | GERM at 16 kHz | -2.6 dB | -2.6 dB |
| | PENTODE at 20 Hz | -6.6 dB | -6.6 dB |
| Engine | Latency | 62 samples | 62 samples at 8x (60 at 4x) |
| | CPU | about 1.5% of an Apple M4 | 3.8 to 5.1% of one core at 8x on a slow x86 test VM (1.2 measured 3.6 to 7.6% on the same machine) |

![Distortion vs drive](docs/thd_vs_drive.png)

![Harmonic fingerprints](docs/harmonics_drive5.png)

![Voicing at drive 0](docs/voicing_drive0.png)

## Where Kiln deliberately differs

| Area | Decapitator (measured) | Kiln | Why |
|---|---|---|---|
| Mix at 50% | Top end dips 3.8 dB at 12 kHz: the processed path runs 1.06 samples behind the dry path, so they comb | Flat (-0.8 dB, exactly halfway, at Drive 0 from 1 kHz to 18.7 kHz) | Dry path is delayed by the exact oversampler latency |
| Auto | A fixed curve: DESK ends up +7.3 LU louder at Drive 5 and +1.3 LU at 10 | Within ±0.1 LU of the dry level at every Drive setting, every style (pink noise, -18 dBFS) | A/B comparisons should be fair. Output still works as a trim with Auto on |
| Aliasing (audible band, 5 kHz tone, full drive) | 44.1 kHz: -28 dB (T) to -36 dB | 44.1 kHz at 8x: -38 dB (TAPE) to -59 dB; at 4x: -29 to -43 dB | Selectable 1x/2x/4x/8x linear-phase oversampling |
| Oversampling choice | fixed | 1x / 2x / 4x / 8x (default 8x) | Lower settings save CPU and latency |
| Germanium accuracy | 41% THD, 9 dB drum squash | 38% THD, 10.7 dB squash | With this circuit structure the two targets pull against each other; Kiln splits the difference |
| Tape drum squash | 11.6 dB | 7.3 dB | The 350's feedback resistor keeps passing transients once the valve clips. Decapitator's Tape squashes harder than the circuit the sources describe; Kiln keeps the circuit |
| Triode treble | +1.9 dB at 16 kHz | +1.7 dB | The hardware is specified within ±1.75 dB to 15 kHz |
| 96 kHz aliasing, valve styles | -77 dB (T), -78 dB (P) | -68 dB (TRIODE), -79 dB (PENTODE) at 8x | The original's valve curves are smoother at very high harmonics than these fits |

Not modelled: transformer hysteresis, power-supply sag, noise and hum.

## Refitting it yourself

Everything in `source/dsp/KilnStyles.h` is generated, and the same C++ engine that runs in the
plugin is exposed to Python, so the fitting is reproducible:

```
cd tools
mkdir -p ../build-tools && g++ -O2 -std=c++17 -shared -fPIC -o ../build-tools/libkiln.so capi.cpp
python3 fit_styles.py TRIODE --write     # fit one style to the targets in fit_styles.py
python3 make_autogain.py                 # regenerate the loudness-matched Auto tables
python3 verify.py                        # voicing, drum squash, aliasing report
python3 make_charts.py                   # the charts in docs/
```

If you own Decapitator, you can measure it directly instead of relying on published numbers: render
the same test tones through both plugins, put the measured values into `TARGETS` in `fit_styles.py`,
and refit. Recompile `libkiln.so` after every `--write`; the Python tools read the compiled table.

## Sources

- Soundtoys Decapitator User's Guide, v5 (signal flow; what each style is modelled on).
- New Goat Audio, "Soundtoys Decapitator review: all 5 styles on test" (bench measurements of v5.5.5, Nov 2026): THD, leading harmonics, voicing, drum peak-to-loudness, aliasing, latency, CPU, Mix and Auto behaviour.
- Thermionic Culture, Culture Vulture operating manual (2005): EF86 / 6AS6 / 5963, T, P1 and P2 modes, bias currents, ±1.75 dB 50 Hz to 15 kHz. Sound On Sound review (2003).
- Ampex 350: Mix, "Resurrecting an Audio Dinosaur" (12SJ7 in the 350, 12AX7/12AT7 in the 351); fixthatmix.com, "Using Ampex preamps" (single-ended output, resistor feedback); GroupDIY and Gearspace threads (12SJ7 heater supply, a measured line response); a converted unit using two 12SJ7s and a 6F6.
- EMI TG12345: euroelectron circuit description (BC109, ±20 V); GroupDIY on the Chandler TG2 (BC184/BC214 mic amp, four-transistor output).
- Neve 1057: GroupDIY threads on early Neve germanium modules (card sets B100, B105, B102; OC44, NKT216, AC107, OC36); AMS Neve on the LO1166 and Marinair transformers.

*Soundtoys and Decapitator are trademarks of Soundtoys, Inc. Kiln is an independent project and is
not affiliated with or endorsed by Soundtoys.*
