"""Checks each Kiln circuit against what the hardware documentation says (not against the fit targets).

Sources:
  Culture Vulture manual (Thermionic Culture, 2005): EF86 in, 6AS6 distortion, 5963 out; +/-1.75 dB 50 Hz-15 kHz
      at a low-distortion setting; T = triode (even harmonics), P1 = pentode.
  Ampex 350: 12SJ7 pentodes into a single-ended output with resistor feedback (Mix, fixthatmix.com, GroupDIY);
      measured line response of a serviced unit: 20 Hz -0.4, 100 Hz -0.3, 10 kHz +1.0, 20 kHz +2.7 dB re 1 kHz.
  EMI TG12345: BC109 silicon class A (euroelectron circuit description, GroupDIY).
  Neve 1057: B100 germanium input card, class A output into the gapped LO1166 (GroupDIY, AMS Neve).
Usage: python3 topology_test.py   (exit status 1 on failure)
"""
import sys
import numpy as np
import kiln_py as K

fails = []


def check(ok, msg):
    print(("  ok   " if ok else "  FAIL ") + msg)
    if not ok:
        fails.append(msg)


def response(style, freqs):
    g = K.gain_at(style, freqs, drive=0.0, level_db=-30.0)          # dB
    return g - K.gain_at(style, [1000.0], drive=0.0, level_db=-30.0)[0]


print("Culture Vulture styles: frequency response at a low-distortion setting")
band = np.geomspace(50, 15000, 24)
for s in (K.STYLES.index("TRIODE"), K.STYLES.index("PENTODE")):
    r = response(s, band)
    check(np.max(np.abs(r)) <= 1.75, f"{K.STYLES[s]:8s} within +/-1.75 dB from 50 Hz to 15 kHz (worst {np.max(np.abs(r)):.2f} dB)")

print("Ampex 350 style: line response re 1 kHz (measured unit in brackets, +/-1 dB allowed)")
pts = {20: -0.4, 100: -0.3, 10000: 1.0, 20000: 2.7}
r = response(K.STYLES.index("TAPE"), list(pts.keys()))
for (f, ref), v in zip(pts.items(), r):
    check(abs(v - ref) <= 1.0, f"TAPE     {f:>5} Hz: {v:+.1f} dB [{ref:+.1f}]")

print("Ampex 350 style: no record-EQ emphasis in the preamp path (a 4 kHz tone distorts like 1 kHz)")
def h23(f0):
    H, _ = K.harmonics(K.STYLES.index("TAPE"), 5.0, f0=f0)
    return 10 * np.log10((H[1] ** 2 + H[2] ** 2) / H[0] ** 2)
d = h23(4000.0) - h23(1000.0)
check(abs(d) < 3.0, f"TAPE     H2+H3 at 4 kHz vs 1 kHz, drive 5: {d:+.1f} dB (record pre-emphasis would push 4 kHz harder)")

print("Single-ended class A stages: second harmonic leads at low drive")
for name in ("DESK", "GERM", "TRIODE"):
    s = K.STYLES.index(name)
    H, thd = K.harmonics(s, 2.0)
    h = K.harmonic_db(H)
    check(h[1] > h[2], f"{name:8s} drive 2: H2 {h[1]:.1f} dB, H3 {h[2]:.1f} dB (THD {thd * 100:.2f}%)")

print("Transistor styles use the bipolar law, valve styles Child's law")
for name, want in (("TAPE", 1), ("DESK", 2), ("GERM", 2), ("TRIODE", 1), ("PENTODE", 1)):
    t = int(round(K.get_style(K.STYLES.index(name))["TYPE"]))
    check(t == want, f"{name:8s} law type {t} (want {want})")
check(K.get_style(K.STYLES.index("TAPE"))["PP_AMT"] == 0.0, "TAPE     has no push-pull stage (the 350's output is single-ended)")
check(K.get_style(K.STYLES.index("TAPE"))["NFB"] > 0.0, "TAPE     has global feedback")

print("\n" + ("ALL PASSED" if not fails else f"{len(fails)} FAILED"))
sys.exit(1 if fails else 0)
