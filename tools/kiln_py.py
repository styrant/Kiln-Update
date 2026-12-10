"""Python access to the Kiln engine (ctypes) plus the measurement suite.

Every measurement here mirrors a published bench test of the reference unit,
so fitted styles can be compared number-for-number (see DESIGN.md).
"""
import ctypes
import os
import numpy as np
from scipy import signal

STYLES = ["TAPE", "DESK", "GERM", "TRIODE", "PENTODE"]
_HERE = os.path.dirname(os.path.abspath(__file__))
_LIB_PATH = os.environ.get("KILN_LIB", os.path.join(_HERE, "..", "build-tools", "libkiln.so"))

lib = ctypes.CDLL(_LIB_PATH)
lib.kiln_create.restype = ctypes.c_void_p
lib.kiln_create.argtypes = [ctypes.c_double, ctypes.c_int, ctypes.c_int]
lib.kiln_destroy.argtypes = [ctypes.c_void_p]
lib.kiln_set.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_double, ctypes.c_int, ctypes.c_double,
                         ctypes.c_double, ctypes.c_int, ctypes.c_double, ctypes.c_int, ctypes.c_double,
                         ctypes.c_double, ctypes.c_int]
lib.kiln_reset.argtypes = [ctypes.c_void_p]
lib.kiln_process.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float), ctypes.c_int]
lib.kiln_latency.argtypes = [ctypes.c_void_p]
lib.kiln_latency.restype = ctypes.c_int
lib.kiln_set_style_param.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_double]
lib.kiln_get_style_param.argtypes = [ctypes.c_int, ctypes.c_int]
lib.kiln_get_style_param.restype = ctypes.c_double
lib.kiln_set_auto.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_double]
lib.kiln_param_count.restype = ctypes.c_int
lib.kiln_auto_points.restype = ctypes.c_int
lib.kiln_auto_step.restype = ctypes.c_double

P_COUNT = lib.kiln_param_count()
PARAM_NAMES = ["SENS", "MAKEUP_DB", "EMPH_HZ", "EMPH_DB", "FOCUS_HZ", "FOCUS_DB", "FOCUS_Q", "XF_AMT", "XF_HZ",
               "XF_DRIVE", "BIAS", "RAIL_POS", "RAIL_NEG", "HARD", "CLAMP_VTH", "CLAMP_RATIO", "CLAMP_TAU_MS",
               "PP_AMT", "PP_DRIVE", "PP_HARD", "HP_HZ", "LS_HZ", "LS_DB", "HS_HZ", "HS_DB", "LP_HZ",
               "TYPE", "IMAX", "IMAX_HARD", "LEAK", "NFB", "VT"]
assert len(PARAM_NAMES) == P_COUNT, (len(PARAM_NAMES), P_COUNT)
PIDX = {n: i for i, n in enumerate(PARAM_NAMES)}


def get_style(s):
    return {n: lib.kiln_get_style_param(s, i) for i, n in enumerate(PARAM_NAMES)}


def set_style(s, d):
    for n, v in d.items():
        lib.kiln_set_style_param(s, PIDX[n], float(v))


def set_auto(s, values):
    for i, v in enumerate(values):
        lib.kiln_set_auto(s, i, float(v))


def run(x, fs=48000, os_stages=2, style=0, drive=0.0, slam=False, tone=0.0, lowcut=10.0, bump=False,
        highcut=22000.0, steep=False, mix=1.0, out_db=0.0, auto=False, compensate_latency=True):
    """Process mono or stereo float array through a fresh engine. Returns output (latency removed)."""
    x = np.asarray(x, dtype=np.float32)
    stereo = x.ndim == 2
    e = lib.kiln_create(fs, 512, os_stages)
    try:
        lib.kiln_set(e, style, drive, int(slam), tone, lowcut, int(bump), highcut, int(steep), mix, out_db, int(auto))
        lib.kiln_reset(e)  # jump straight to the target params (no smoothing ramp)
        lat = lib.kiln_latency(e)
        pad = np.zeros((lat,) + x.shape[1:], dtype=np.float32)
        xin = np.concatenate([x, pad]) if compensate_latency else x.copy()
        if stereo:
            L = np.ascontiguousarray(xin[:, 0]); R = np.ascontiguousarray(xin[:, 1])
            lib.kiln_process(e, L.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
                             R.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), len(L))
            y = np.stack([L, R], axis=1)
        else:
            L = np.ascontiguousarray(xin)
            lib.kiln_process(e, L.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), None, len(L))
            y = L
        return y[lat:] if compensate_latency else y
    finally:
        lib.kiln_destroy(e)


# ───────────────────────── measurements ─────────────────────────
def dbfs(level_db):
    return 10 ** (level_db / 20)


def sine(f, level_db, dur, fs):
    t = np.arange(int(dur * fs)) / fs
    return (dbfs(level_db) * np.sin(2 * np.pi * f * t)).astype(np.float32)


def harmonics(style, drive, level_db=-18.0, f0=1000.0, fs=48000, os_stages=2, nh=40, **kw):
    """Steady-state harmonic amplitudes H1..Hn (linear) and THD_F (ratio), like a bench analyser."""
    dur = 1.0
    x = sine(f0, level_db, dur, fs)
    y = run(x, fs=fs, os_stages=os_stages, style=style, drive=drive, **kw)
    # analyse the last 0.5 s: an integer number of cycles for exact bins
    n = int(0.5 * fs)
    seg = y[-n:].astype(np.float64)
    seg = seg - seg.mean()
    win = signal.windows.blackmanharris(n)
    spec = np.abs(np.fft.rfft(seg * win)) * 2 / win.sum()
    freqs = np.fft.rfftfreq(n, 1 / fs)
    H = []
    for k in range(1, nh + 1):
        fk = k * f0
        if fk >= fs / 2 - 100:
            break
        b = int(round(fk / (fs / n)))
        H.append(spec[b - 3:b + 4].max())
    H = np.array(H)
    thd = np.sqrt(np.sum(H[1:] ** 2)) / H[0]
    return H, thd


def harmonic_db(H):
    return 20 * np.log10(H / H[0] + 1e-30)


def gain_at(style, freqs, drive=0.0, level_db=-18.0, fs=48000, os_stages=2, **kw):
    """Small-signal-ish frequency response from steady sine tones (dB, absolute)."""
    out = []
    for f in freqs:
        dur = max(0.3, 30.0 / f)
        x = sine(f, level_db, dur, fs)
        y = run(x, fs=fs, os_stages=os_stages, style=style, drive=drive, **kw)
        n = int(min(len(y) // 2, max(fs * 0.1, 10 * fs / f)))
        seg = y[-n:].astype(np.float64)
        t = np.arange(len(y))[-n:] / fs
        c = np.sum(seg * np.cos(2 * np.pi * f * t)) * 2 / n
        s_ = np.sum(seg * np.sin(2 * np.pi * f * t)) * 2 / n
        out.append(20 * np.log10(np.hypot(c, s_) / dbfs(level_db)))
    return np.array(out)


# ITU-R BS.1770 K-weighting + integrated-ish loudness (single gate is enough for test material)
def k_weight(x, fs):
    # stage 1: high shelf, stage 2: high-pass (coefficients derived for arbitrary fs)
    f0 = 1681.974450955533; G = 3.999843853973347; Q = 0.7071752369554196
    K = np.tan(np.pi * f0 / fs); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    y = signal.lfilter(b, a, x, axis=0)
    f0 = 38.13547087602444; Q = 0.5003270373238773
    K = np.tan(np.pi * f0 / fs)
    a0 = 1 + K / Q + K * K
    b = [1, -2, 1]
    a = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    return signal.lfilter(b, a, y, axis=0)


def lufs(x, fs):
    x = np.asarray(x, dtype=np.float64)
    if x.ndim == 1:
        x = x[:, None]
    y = k_weight(x, fs)
    blk = int(0.4 * fs); hop = int(0.1 * fs)
    ms = []
    for i in range(0, len(y) - blk, hop):
        ms.append(np.mean(np.sum(y[i:i + blk] ** 2, axis=1)))
    ms = np.array(ms)
    l = -0.691 + 10 * np.log10(ms + 1e-20)
    ms = ms[l > -70]
    if len(ms) == 0:
        return -120.0
    ungated = -0.691 + 10 * np.log10(np.mean(ms))
    ms2 = ms[(-0.691 + 10 * np.log10(ms)) > ungated - 10]
    return -0.691 + 10 * np.log10(np.mean(ms2))


def plr(x, fs):
    peak = 20 * np.log10(np.max(np.abs(x)) + 1e-20)
    return peak - lufs(x, fs)


def pink_noise(dur, fs, rms_db=-18.0, seed=1):
    rng = np.random.default_rng(seed)
    n = int(dur * fs)
    w = rng.standard_normal(n)
    # Voss-McCartney-ish via 1/f filter (Paul Kellet's refined method)
    b = [0.049922035, -0.095993537, 0.050612699, -0.004408786]
    a = [1, -2.494956002, 2.017265875, -0.522189400]
    p = signal.lfilter(b, a, w)
    p = p / np.sqrt(np.mean(p ** 2)) * dbfs(rms_db)
    return p.astype(np.float32)


def drum_loop(fs=48000, bars=4, bpm=100, seed=3):
    """Synthetic kick/snare/hat loop used for the transient (peak-to-loudness) test."""
    rng = np.random.default_rng(seed)
    beat = 60 / bpm
    n = int(bars * 4 * beat * fs)
    out = np.zeros(n)
    t = np.arange(int(0.6 * fs)) / fs
    kick = np.sin(2 * np.pi * (45 * t + (120 - 45) * 0.03 * (1 - np.exp(-t / 0.03)))) * np.exp(-t / 0.18)
    kick += 0.3 * np.exp(-t / 0.004) * rng.standard_normal(len(t)) * (t < 0.01)
    tn = np.arange(int(0.4 * fs)) / fs
    snare_noise = signal.lfilter(*signal.butter(2, [1500 / (fs / 2), 9000 / (fs / 2)], 'band'), rng.standard_normal(len(tn)))
    snare = 0.55 * np.sin(2 * np.pi * 185 * tn) * np.exp(-tn / 0.07) + 0.9 * snare_noise * np.exp(-tn / 0.09)
    th = np.arange(int(0.12 * fs)) / fs
    hat = signal.lfilter(*signal.butter(2, 7000 / (fs / 2), 'high'), rng.standard_normal(len(th))) * np.exp(-th / 0.025)
    for bar in range(bars):
        for b in range(4):
            pos = int((bar * 4 + b) * beat * fs)
            if b in (0, 2):
                seg = kick[: max(0, min(len(kick), n - pos))]; out[pos:pos + len(seg)] += seg
            if b in (1, 3):
                seg = snare[: max(0, min(len(snare), n - pos))]; out[pos:pos + len(seg)] += 0.8 * seg
            for e8 in range(2):
                p8 = pos + int(e8 * beat / 2 * fs)
                seg = hat[: max(0, min(len(hat), n - p8))]; out[p8:p8 + len(seg)] += 0.25 * seg
    out /= np.max(np.abs(out))
    out *= dbfs(-3.0)
    return out.astype(np.float32)


def alias_level(style, drive, f0, fs, os_stages, level_db=-18.0, fmax=20000.0, **kw):
    """Strongest non-harmonic component in the audible band (<= fmax) relative to the tone (dB)."""
    x = sine(f0, level_db, 1.0, fs)
    y = run(x, fs=fs, os_stages=os_stages, style=style, drive=drive, **kw)
    n = int(0.5 * fs)
    seg = y[-n:].astype(np.float64)
    win = signal.windows.blackmanharris(n)
    spec = np.abs(np.fft.rfft((seg - seg.mean()) * win)) * 2 / win.sum()
    freqs = np.fft.rfftfreq(n, 1 / fs)
    fund = spec[int(round(f0 / (fs / n))) - 3: int(round(f0 / (fs / n))) + 4].max()
    mask = np.ones_like(spec, dtype=bool)
    for k in range(0, 200):
        fk = k * f0
        if fk > fs / 2 + 10: break
        mask &= np.abs(freqs - fk) > 25
    mask &= (freqs > 30) & (freqs <= fmax)
    return 20 * np.log10(spec[mask].max() / fund)
