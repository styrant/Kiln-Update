"""Fit each Kiln style to the published bench measurements of the reference unit.

Targets (1 kHz sine, -18 dBFS, 48 kHz; source: bench test of v5.5.5, Nov 2026):
  THD at full drive: A 35% (flat from drive 7.5), N 41%, E 57%, T and P 57-65%
  THD at drive 5:    E 28%
  Leading harmonic at drive 5: E, T, P even; A, N odd. N: H3 = H2 + 6.4 dB. T: H2 = H3 + 6.3 dB.
Voicing targets (drive 0) are set directly in the style table (shelves and filters).

Usage: python3 fit_styles.py [STYLE ...]   -> prints fitted rows; --write updates KilnStyles.h
"""
import sys
import numpy as np
from scipy import optimize
import kiln_py as K

D_FULL = 10.0


_DRUMS = K.drum_loop(48000, bars=2)
_PLR_DRY = K.plr(_DRUMS, 48000)
PLR_TARGET = {0: 11.6, 1: 9.0, 2: 9.0, 3: 6.8, 4: 8.0}


def measure(s, drives=(0, 5, 7.5, 10), extras=True):
    out = {}
    for d in drives:
        H, thd = K.harmonics(s, d)
        out[d] = (K.harmonic_db(H), thd * 100)
    if extras:
        out["plr"] = _PLR_DRY - K.plr(K.run(_DRUMS, style=s, drive=10), 48000)
        out["alias"] = K.alias_level(s, 10, 5000, 48000, 2)
    return out


def common(s, m, w_plr=1.0):
    return w_plr * ((m["plr"] - PLR_TARGET[s]) / 1.0) ** 2 + soft_range(m["alias"], -200, -42, 3)


def soft_range(v, lo, hi, scale):
    if v < lo: return ((lo - v) / scale) ** 2
    if v > hi: return ((v - hi) / scale) ** 2
    return 0.0


TARGETS = {
    0: dict(  # TAPE
        # 12SJ7 pentodes into a single-ended 6F6 with resistor feedback (no push-pull, no record EQ in the preamp path)
        # LEAK here is the feedthrough of the feedback resistor: once the valve clips, the input still reaches the output.
        free={"SENS": (0.1, 6), "BIAS": (-0.9, -0.05), "RAIL_POS": (0.02, 0.6), "RAIL_NEG": (0.3, 2.0),
              "HARD": (0.05, 0.6), "IMAX": (1.2, 6), "IMAX_HARD": (0, 1.5), "NFB": (0, 20), "CLAMP_RATIO": (0.2, 12),
              "CLAMP_TAU_MS": (5, 200), "LEAK": (0, 0.15), "XF_DRIVE": (0.5, 4)},
        loss=lambda m: ((m[10][1] - 35) / 1.5) ** 2 + ((m[7.5][1] - 35) / 2.0) ** 2
        + soft_range(m[5][0][2] - m[5][0][1], 6, 15, 2) + soft_range(m[0][1], 0, 1.0, 0.3)
        + soft_range(m[5][1], 20, 32, 4) + common(0, m, 0.5)),
    1: dict(  # DESK
        # BC109 class A: degenerated bipolar law, collector ceiling, coupling-cap clamp
        free={"SENS": (0.1, 4), "BIAS": (-0.5, 0.5), "RAIL_NEG": (0.05, 2.0), "VT": (0.01, 0.2),
              "CLAMP_VTH": (0.1, 1.5), "CLAMP_RATIO": (0, 8), "IMAX": (1.2, 6), "IMAX_HARD": (0, 1.2)},
        loss=lambda m: ((m[5][1] - 28) / 1.0) ** 2 + ((m[10][1] - 57) / 1.5) ** 2
        + soft_range(m[5][0][1] - m[5][0][2], 3, 12, 1.5) + soft_range(m[0][1], 0, 1.5, 0.3) + common(1, m, 0.5)),
    2: dict(  # GERM
        # germanium class A into a gapped transformer: bipolar law, collector leakage, ceiling
        free={"SENS": (0.1, 6), "BIAS": (-0.5, 0.5), "RAIL_NEG": (0.05, 2.0), "VT": (0.01, 0.2),
              "IMAX": (1.2, 6), "IMAX_HARD": (0, 1.5), "LEAK": (0, 0.05)},
        loss=lambda m: ((m[10][1] - 41) / 2.0) ** 2 + ((m[5][0][2] - m[5][0][1] - 6.4) / 0.7) ** 2
        + soft_range(m[0][1], 0, 1.5, 0.3) + soft_range(m[5][1], 18, 32, 4) + common(2, m)),
    3: dict(  # TRIODE
        free={"SENS": (0.1, 4), "BIAS": (-0.9, -0.05), "RAIL_POS": (0.02, 0.6), "RAIL_NEG": (0.3, 2.0),
              "HARD": (0.12, 0.6), "CLAMP_RATIO": (0.2, 8), "CLAMP_TAU_MS": (5, 150), "PP_AMT": (0, 0.6), "PP_DRIVE": (0.2, 3)},
        loss=lambda m: ((m[10][1] - 61) / 1.5) ** 2 + ((m[5][0][1] - m[5][0][2] - 6.3) / 0.7) ** 2
        + soft_range(m[0][1], 0, 2.0, 0.3) + soft_range(m[5][1], 18, 34, 4) + common(3, m)),
    4: dict(  # PENTODE
        free={"SENS": (0.1, 4), "BIAS": (-0.9, -0.05), "RAIL_POS": (0.02, 0.6), "RAIL_NEG": (0.3, 2.0),
              "HARD": (0.12, 0.6), "CLAMP_RATIO": (0.2, 8), "IMAX": (1.2, 6), "IMAX_HARD": (0, 1.2),
              "PP_AMT": (0, 1), "PP_DRIVE": (0.2, 3)},
        loss=lambda m: ((m[10][1] - 61) / 1.5) ** 2 + soft_range(m[5][0][1] - m[5][0][2], 2, 10, 1.0)
        + soft_range(m[0][1], 0, 1.5, 0.3) + soft_range(m[5][1], 22, 38, 4) + common(4, m, 0.5)),
}


def fit(s, iters=600, seed=0, restarts=3):
    spec = TARGETS[s]
    names = list(spec["free"].keys())
    lo = np.array([spec["free"][n][0] for n in names]); hi = np.array([spec["free"][n][1] for n in names])
    start = K.get_style(s)
    x0 = np.array([(np.clip(start[n], lo[i], hi[i]) - lo[i]) / (hi[i] - lo[i]) for i, n in enumerate(names)])

    def apply(z):
        z = np.clip(z, 0, 1)
        vals = {n: lo[i] + z[i] * (hi[i] - lo[i]) for i, n in enumerate(names)}
        if 0.5 < K.get_style(s)["TYPE"] < 1.5 and "BIAS" in vals:
            vals["CLAMP_VTH"] = -vals["BIAS"]       # grid/base conduction starts at 0 V
        K.set_style(s, vals)
        return vals

    best = [np.inf, None]

    def f(z):
        apply(z)
        try:
            m = measure(s)
            L = spec["loss"](m)
        except Exception:
            L = 1e6
        L += 50 * np.sum(np.clip(-z, 0, None) ** 2 + np.clip(z - 1, 0, None) ** 2)
        if L < best[0]:
            best[0], best[1] = L, z.copy()
        return L

    rng = np.random.default_rng(seed)
    z = x0
    for restart in range(restarts):
        r = optimize.minimize(f, z, method="Nelder-Mead",
                              options=dict(maxiter=iters, xatol=1e-3, fatol=1e-3, initial_simplex=None, adaptive=True))
        z = np.clip(best[1] + rng.normal(0, 0.05, size=len(best[1])), 0, 1)
        if best[0] < 0.05:
            break
    vals = apply(best[1])
    return vals, best[0]


def report(s):
    m = measure(s, drives=(0, 2.5, 5, 7.5, 10))
    print(f"  {K.STYLES[s]:8s} PLR reduction {m['plr']:.1f} dB (target {PLR_TARGET[s]}), alias@48k 5kHz full drive 4x {m['alias']:.1f} dB")
    thd = [m[d][1] for d in (0, 2.5, 5, 7.5, 10)]
    h = m[5][0]
    print(f"  {K.STYLES[s]:8s} THD% d0/2.5/5/7.5/10: " + " ".join(f"{v:5.1f}" for v in thd)
          + f"  | d5 H2 {h[1]:6.1f}  H3 {h[2]:6.1f}  H4 {h[3]:6.1f}  H5 {h[4]:6.1f} dB")


def write_header(path="../source/dsp/KilnStyles.h"):
    src = open(path).read()
    start = src.index("inline double kStyleTable[kNumStyles][P_COUNT] = {")
    end = src.index("};", start) + 2
    labels = ['TAPE (Ampex 350: 12SJ7 pentodes into a single-ended 6F6 output, resistor feedback, transformers)', 'DESK (EMI TG12345: BC109 silicon class A, transformer coupled)', 'GERM (Neve 1057: B100 germanium input, class A output into the gapped LO1166)', 'TRIODE (Culture Vulture T: EF86 in, 6AS6 triode-connected, 5963 out)', 'PENTODE (Culture Vulture P1: EF86 in, 6AS6 pentode, 5963 out)']
    rows = []
    for s in range(5):
        st = K.get_style(s)
        vals = [st[n] for n in K.PARAM_NAMES]
        chunks = [", ".join(f"{v:.6g}" for v in vals[i:i + 10]) for i in range(0, len(vals), 10)]
        rows.append(f"    // {labels[s]}\n    {{ " + ",\n      ".join(chunks) + " },")
    table = "inline double kStyleTable[kNumStyles][P_COUNT] = {\n    // " + " | ".join(K.PARAM_NAMES) + "\n" + "\n".join(rows) + "\n};"
    open(path, "w").write(src[:start] + table + src[end:])
    print("wrote", path)


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    styles = [K.STYLES.index(a) for a in args] if args else range(5)
    print("before:")
    for s in styles: report(s)
    for s in styles:
        vals, L = fit(s)
        print(f"fitted {K.STYLES[s]} loss={L:.3f}: " + ", ".join(f"{k}={v:.4g}" for k, v in vals.items()))
        report(s)
    if "--write" in sys.argv:
        write_header()
