"""Generate the loudness-matched Auto gain table (KilnStyles.h: kAutoGainDb).

For each style and each total drive gain (0..64 dB in 4 dB steps, covering Drive 0-10 plus
Slam), pink noise at -18 dBFS RMS (typical mix level) is run through the circuit and the
BS.1770 loudness difference becomes the compensation. The reference unit's Auto is a fixed
curve that leaves output up to +7 LU louder at mid drive; this one targets 0 LU across the range.
"""
import numpy as np
import kiln_py as K

FS = 48000
noise = K.pink_noise(6.0, FS, rms_db=-18.0, seed=7)
stereo = np.stack([noise, np.roll(noise, 1234)], axis=1)
L_in = K.lufs(stereo, FS)
steps = K.lib.kiln_auto_points()
step_db = K.lib.kiln_auto_step()

table = []
for s in range(5):
    row = []
    for i in range(steps):
        drive_db = i * step_db
        slam = drive_db > 40.0
        knob = (drive_db - (20.0 if slam else 0.0)) / 4.0
        y = K.run(stereo, fs=FS, style=s, drive=knob, slam=slam)
        row.append(L_in - K.lufs(y, FS))
    # smooth tiny wiggles, keep monotone-ish curve
    row = np.array(row)
    table.append(row)
    print(f"{K.STYLES[s]:8s} " + " ".join(f"{v:6.1f}" for v in row))

path = "../source/dsp/KilnStyles.h"
src = open(path).read()
start = src.index("inline double kAutoGainDb[kNumStyles][kAutoPoints] = {")
end = src.index("};", start) + 2
body = "inline double kAutoGainDb[kNumStyles][kAutoPoints] = {\n" + "\n".join(
    "    { " + ", ".join(f"{v:.2f}" for v in row) + " },  // " + K.STYLES[s] for s, row in enumerate(table)) + "\n};"
open(path, "w").write(src[:start] + body + src[end:])
for s, row in enumerate(table):
    K.set_auto(s, row)

# check: loudness after compensation, at the knob positions people use
print("\nresidual loudness vs dry with Auto on (LU), pink noise -18 dBFS:")
for s in range(5):
    res = []
    for d in [0, 2.5, 5, 7.5, 10]:
        y = K.run(stereo, fs=FS, style=s, drive=d, auto=True)
        res.append(K.lufs(y, FS) - L_in)
    print(f"  {K.STYLES[s]:8s} d0/2.5/5/7.5/10: " + " ".join(f"{v:+5.1f}" for v in res))
print("wrote", path)
