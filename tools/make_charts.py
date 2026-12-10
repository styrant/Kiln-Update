"""Render the design-doc charts straight from the engine (docs/*.png)."""
import os
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import kiln_py as K

OUT = os.path.join(os.path.dirname(__file__), "..", "docs")
os.makedirs(OUT, exist_ok=True)

SERIES = ["#257de0", "#f47230", "#00b894", "#f2a600", "#ee7fac"]   # validated categorical order
TEXT, TEXT2, GRID, SURF = "#191919", "#666666", "#e6e6e6", "#ffffff"
PX = 72 / 100   # 1 CSS px in points at dpi 100
plt.rcParams.update({
    "font.family": "DejaVu Sans", "font.size": 10.5, "text.color": TEXT, "axes.labelcolor": TEXT2,
    "xtick.color": TEXT2, "ytick.color": TEXT2, "axes.edgecolor": GRID, "axes.linewidth": 1 * PX,
    "figure.facecolor": SURF, "axes.facecolor": SURF, "savefig.facecolor": SURF,
})


def style_axes(ax):
    ax.grid(True, color=GRID, linewidth=1 * PX)
    ax.set_axisbelow(True)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    ax.tick_params(length=0)


# ── 1. THD vs drive, with the published reference measurements ─────────────────
drives = np.linspace(0, 10, 21)
pub = {0: {10: 35, 7.5: 35}, 1: {5: 28, 10: 57}, 2: {10: 41}, 3: {10: 61}, 4: {10: 61}}
pub_band = {3: (57, 65), 4: (57, 65)}
fig, ax = plt.subplots(figsize=(9.6, 5.0), dpi=100)
style_axes(ax)
ends = []
for s in range(5):
    thd = [K.harmonics(s, d)[1] * 100 for d in drives]
    ax.plot(drives, thd, color=SERIES[s], lw=2 * PX * 1.4, solid_capstyle="round", label=K.STYLES[s], zorder=3)
    ends.append((thd[-1], s))
    for d, v in pub[s].items():
        ax.scatter([d], [v], s=70, facecolor=SURF, edgecolor=SERIES[s], linewidth=2 * PX * 1.4, zorder=5)
ax.scatter([], [], s=70, facecolor=SURF, edgecolor=TEXT2, linewidth=2 * PX * 1.4, label="published measurement")
# end labels, nudged apart
ends.sort()
last = -99
for v, s in ends:
    y = max(v, last + 3.2)
    ax.text(10.18, y, K.STYLES[s], va="center", fontsize=10, color=TEXT)
    last = y
ax.set_xlim(0, 11.3)
ax.set_ylim(0, 70)
ax.set_xticks(range(0, 11))
ax.set_xlabel("Drive (1 kHz sine at -18 dBFS, 48 kHz)")
ax.set_ylabel("THD (%)")
ax.set_title("Distortion vs drive: Kiln's fitted circuits against the reference unit's bench numbers",
             loc="left", fontsize=12, color=TEXT, pad=12)
ax.legend(loc="upper left", frameon=False, ncol=3, fontsize=9.5)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "thd_vs_drive.png"), dpi=200)
plt.close(fig)

# ── 2. Harmonic fingerprints at drive 5 (small multiples) ─────────────────────
FLOOR = -70
fig, axes = plt.subplots(1, 5, figsize=(12.0, 3.6), dpi=100, sharey=True)
leads = ["odd leads", "even leads", "odd leads\nH3 = H2 + 6.4 dB", "even leads\nH2 = H3 + 6.3 dB", "even leads"]
for s, ax in enumerate(axes):
    H, thd = K.harmonics(s, 5)
    hd = K.harmonic_db(H)[1:9]   # H2..H9
    ks = np.arange(2, 10)
    cols = [SERIES[0] if k % 2 == 0 else SERIES[1] for k in ks]
    ax.bar(ks, hd - FLOOR, bottom=FLOOR, width=0.72, color=cols, edgecolor=SURF, linewidth=2 * PX, zorder=3)
    style_axes(ax)
    ax.grid(axis="x", visible=False)
    ax.set_xticks(ks)
    ax.set_xticklabels([f"H{k}" for k in ks], fontsize=8.5)
    ax.set_ylim(FLOOR, 0)
    ax.set_title(f"{K.STYLES[s]}\nTHD {thd*100:.0f}%", fontsize=10.5, color=TEXT, loc="left")
    ax.text(0.98, 0.97, f"published:\n{leads[s]}", transform=ax.transAxes, fontsize=7.8, color=TEXT2, va="top", ha="right")
axes[0].set_ylabel("dB relative to fundamental")
from matplotlib.patches import Patch
fig.legend(handles=[Patch(color=SERIES[0], label="even harmonics"), Patch(color=SERIES[1], label="odd harmonics")],
           loc="lower center", ncol=2, frameon=False, fontsize=9.5, bbox_to_anchor=(0.5, -0.02))
fig.suptitle("Harmonic fingerprint of each circuit at Drive 5 (1 kHz, -18 dBFS)", x=0.01, ha="left", fontsize=12, color=TEXT)
fig.tight_layout(rect=(0, 0.06, 1, 1))
fig.savefig(os.path.join(OUT, "harmonics_drive5.png"), dpi=200)
plt.close(fig)

# ── 3. Voicing at drive 0 ─────────────────────────────────────────────────────
freqs = np.geomspace(20, 20000, 40)
fig, ax = plt.subplots(figsize=(9.6, 4.4), dpi=100)
style_axes(ax)
pub_pts = {1: (16000, 2.6), 2: (16000, -2.6), 3: (16000, 1.9), 4: (20, -6.6)}
ends = []
for s in range(5):
    g = K.gain_at(s, freqs, drive=0)
    g1k = K.gain_at(s, [1000], drive=0)[0]
    r = g - g1k
    ax.semilogx(freqs, r, color=SERIES[s], lw=2 * PX * 1.4, label=K.STYLES[s], zorder=3)
    if s in pub_pts:
        ax.scatter([pub_pts[s][0]], [pub_pts[s][1]], s=70, facecolor=SURF, edgecolor=SERIES[s], linewidth=2 * PX * 1.4, zorder=5)
ax.scatter([], [], s=70, facecolor=SURF, edgecolor=TEXT2, linewidth=2 * PX * 1.4, label="published measurement")
ax.set_xlim(20, 20000)
ax.set_ylim(-8, 4)
ax.set_xticks([20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000])
ax.set_xticklabels(["20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"])
ax.set_xlabel("Frequency (Hz)")
ax.set_ylabel("dB relative to 1 kHz")
ax.set_title("Voicing at Drive 0: the linear colour each circuit adds before it distorts", loc="left", fontsize=12, color=TEXT, pad=12)
ax.legend(loc="lower right", frameon=False, ncol=3, fontsize=9.5)
fig.tight_layout()
fig.savefig(os.path.join(OUT, "voicing_drive0.png"), dpi=200)
plt.close(fig)
print("charts written to", os.path.abspath(OUT))
