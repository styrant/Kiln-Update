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
| 4 | **Emphasis around the clipper** | TAPE's "ultra smooth" top that never gets harsher | TAPE's THD freezes at 35% from Drive 7.5 to 10: the waveform squares off, then de-emphasis files the corners |
| 5 | **Fixed linear voicing per style** | Colour even at Drive 0 | DESK +2.6 dB and TRIODE +1.9 dB at 16 kHz, GERM -2.6 dB, PENTODE -6.6 dB at 20 Hz |

The rest of this document explains each style, then shows how close Kiln gets.

## Signal flow

```
in ──┬──────────────────────────────────────────────────────────── dry, latency matched ──┐
     └─ Low Cut (+Bump) ─ Tone tilt ─ Drive (+Slam) ─ ↑8x ─ CIRCUIT ─ ↓8x ─ DC ─ High Cut ─ Output ─ Mix ─ out
        ╰──────── before the circuit ──────────╯        ╰ oversampled ╯        ╰─ after ─╯
```

`CIRCUIT` is one of five style cores built from the same blocks, in this order:

1. **Emphasis pair**: a high shelf boosts treble into the circuit and the exact inverse cuts it after (TAPE).
2. **Transformer core**: flux is the integral of voltage, so bass builds more flux than treble at the same level. When the flux saturates, bass peaks get pulled down and grow low harmonics (DESK, GERM, TAPE's output transformer).
3. **Coupling-cap clamp**: when the grid (or base) conducts on positive peaks, it charges the coupling capacitor and shifts the operating point; the charge leaks away over tens of milliseconds (DESK, TRIODE, PENTODE).
4. **Gain stage**: either a solid-state soft saturator with independent rails (TAPE, GERM) or a class-A law: Child's 3/2-power current above a soft cutoff, grid conduction limiting the positive swing, and an optional current ceiling (DESK, TRIODE, PENTODE).
5. **Push-pull output stage**: symmetric clipping that cancels even harmonics (TAPE, a little PENTODE).
6. **Voicing**: fixed shelves and filters that set the Drive 0 response.

Everything except the voicing is normalised to unity small-signal gain, so the core only adds
distortion, dynamics and colour; Drive itself is the level control, as on the original.

## The five styles

### TAPE (A: Ampex 350 tape preamp)
The Ampex 350/351 electronics are valve preamps: a 12AX7 gain stage, a phase inverter, and a
push-pull output stage. Push-pull cancels even harmonics, so this style leads with the 3rd.
Decapitator calls it "ultra smooth", and the measurements show why: THD rises to 35% and then stops
moving (35.3% at Drive 7.5, 35.4% at 10). A sine driven into hard clipping becomes a square wave
whose harmonic ratios are fixed; THD can only freeze below the square wave's 48% if something files
the harmonics down afterwards. Kiln models that with tape-style pre-emphasis (+9.6 dB shelf at
8 kHz into the circuit, the inverse after). It also explains why TAPE flattens drums the most
(11.6 dB of peak-to-loudness reduction): it is the most symmetric, fully clipped style.

### DESK (E: Chandler/EMI TG channel)
A transistor console channel with input and output transformers. The class-A transistor stage
gives a 2nd-harmonic lead. The transformer gives the "beefy lows". The voicing gives the "airy" top
(+2.6 dB at 16 kHz). Its full-drive THD of 57% needs the clamp: base current charges the coupling
cap and the clipping turns lopsided.

### GERM (N: Neve 1057 germanium channel)
Early Neve modules used germanium transistors (NKT216 class), which have a softer knee than
silicon, plus transformer coupling. The measured character is odd-leaning with real even content
(H3 sits 6.4 dB above H2), a darker top (-2.6 dB at 16 kHz) and a THD ceiling of 41%, below a square
wave. Kiln models a soft germanium stage with a small linear "leak" past the knee (local feedback),
so it never fully squares off. This is the hardest style to pin down from the published data; see
*Where Kiln differs* below.

### TRIODE (T: Thermionic Culture Vulture, triode mode)
The Culture Vulture's 6AS6 strapped as a triode. Child's 3/2-power law means the stage *expands*
on one half of the waveform before it clips, which is where the strong 2nd harmonic comes from
(H2 6.3 dB above H3 at Drive 5). Grid conduction charges the coupling cap on heavy peaks and slides
the bias toward cutoff. That shrinks the conduction angle, which pushes THD past 60% at full drive
and makes the waveform strongly asymmetric. Once the DC is removed, asymmetric waveforms keep more
of their peaks, which is why TRIODE squashes drums the least (6.8 dB) and feels punchy. The clamp
recovers over 136 ms, so heavy notes bloom and settle.

### PENTODE (P: Culture Vulture, pentode mode)
The 6AS6 as a pentode: much more gain and a sharp plate knee. Perhaps surprisingly, the
measurements show it still *leads with even harmonics* at Drive 5 (single-ended stages are
asymmetric). The odd, aggressive character the manual describes arrives as you drive harder and
both the plate knee and the push-pull-style limiting come in. Small coupling caps give it thin lows
(-6.6 dB at 20 Hz).

## How close Kiln gets

All numbers use a 1 kHz sine at -18 dBFS and 48 kHz, matching the published test.
Drum squash is the peak-to-loudness reduction on a drum loop at Drive 10 with Auto on (published
loop: dry PLR 18.7 dB; Kiln's synthetic loop: 18.0 dB).

| Style | Measure | Decapitator (published) | Kiln |
|---|---|---|---|
| TAPE | THD at Drive 7.5 / 10 | 35.3% / 35.4% | 34.6% / 35.5% |
| | Leading harmonic, Drive 5 | odd | odd (H3 -11.6 dB, H2 -26.7 dB) |
| | Drum squash | 11.6 dB | 12.2 dB |
| DESK | THD at Drive 5 / 10 | 28% / 57% | 28.0% / 57.0% |
| | Leading harmonic, Drive 5 | even | even (H2 -11.6 dB, H3 -21.9 dB) |
| | Drum squash | about 9 dB | 8.8 dB |
| GERM | THD at Drive 10 | 41% | 37.3% |
| | H3 minus H2, Drive 5 | +6.4 dB | +6.4 dB |
| | Drum squash | about 9 dB | 10.3 dB |
| TRIODE | THD at Drive 10 | 57-65% | 60.2% |
| | H2 minus H3, Drive 5 | +6.3 dB | +6.3 dB |
| | Drum squash | 6.8 dB | 6.8 dB |
| PENTODE | THD at Drive 10 | 57-65% | 61.0% |
| | Leading harmonic, Drive 5 | even | even (H2 -11.5 dB, H3 -14.7 dB) |
| | Drum squash | 8 dB | 8.1 dB |
| Voicing, Drive 0 | DESK / TRIODE at 16 kHz | +2.6 / +1.9 dB | +2.6 / +2.0 dB |
| | GERM at 16 kHz | -2.6 dB | -2.6 dB |
| | PENTODE at 20 Hz | -6.6 dB | -6.6 dB |
| Engine | Latency | 62 samples | 62 samples at 8x (60 at 4x) |
| | CPU | about 1.5% of an Apple M4 | about 2% of one core at 8x (x86 test VM) |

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
| Germanium accuracy | 41% THD, 9 dB drum squash | 37% THD, 10.3 dB squash | With this circuit structure the two targets pull against each other; Kiln splits the difference |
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
- Sound On Sound reviews of the Thermionic Culture Vulture (6AS6 triode/pentode modes) and of Ampex 350/351-derived preamps (12AX7 gain stage, push-pull output).
- GroupDIY threads on early Neve germanium modules (1057 card set; NKT216 transistors).

*Soundtoys and Decapitator are trademarks of Soundtoys, Inc. Kiln is an independent project and is
not affiliated with or endorsed by Soundtoys.*
