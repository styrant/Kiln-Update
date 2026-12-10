import numpy as np, kiln_py as K
np.set_printoptions(precision=1, suppress=True)
fs = 48000
print("VOICING @ drive 0 (dB rel 1 kHz)   20Hz   100Hz  10kHz  16kHz  20kHz | 1k gain   published")
pub = {0:"flat, top rises slightly; -2 dB mids", 1:"+2.6 dB @16k", 2:"-2.6 dB @16k", 3:"+1.9 dB @16k", 4:"-6.6 dB @20Hz"}
for s in range(5):
    g = K.gain_at(s, [20, 100, 1000, 10000, 16000, 20000], drive=0)
    r = g - g[2]
    print(f"  {K.STYLES[s]:8s}                {r[0]:6.1f} {r[1]:6.1f} {r[3]:6.1f} {r[4]:6.1f} {r[5]:6.1f} | {g[2]:5.1f}    {pub[s]}")
drums = K.drum_loop(fs)
plr_dry = K.plr(drums, fs)
print(f"\nTRANSIENTS: synthetic drum loop, dry PLR {plr_dry:.1f} dB (published loop: 18.7 dB)")
pubplr = {0: 11.6, 1: 9.0, 2: 9.0, 3: 6.8, 4: 8.0}
res = {}
for s in range(5):
    y = K.run(drums, fs=fs, style=s, drive=10)
    res[s] = plr_dry - K.plr(y, fs)
order = sorted(res, key=lambda s: -res[s])
for s in order:
    print(f"  {K.STYLES[s]:8s} PLR reduction {res[s]:5.1f} dB   (published {pubplr[s]:4.1f})")
print("  model order:", " > ".join(K.STYLES[s] for s in order), "| published: TAPE > DESK~GERM > PENTODE > TRIODE")
print("\nALIASING at full drive (strongest non-harmonic vs tone, dB). Published reference unit in brackets.")
pubal = {(44100,5000):{0:"-31..-36",1:"-31..-36",2:"-31..-36",3:"-28",4:"-31..-36"}, (96000,5000):{0:"-48..-50",1:"-48..-50",2:"-48..-50",3:"-77",4:"-78"}}
for (sr, f0) in [(44100, 5000), (44100, 9000), (96000, 5000)]:
    row = []
    for s in range(5):
        a1 = K.alias_level(s, 10, f0, sr, 0)
        a4 = K.alias_level(s, 10, f0, sr, 2)
        row.append(f"{K.STYLES[s]} {a1:6.1f}/{a4:6.1f}")
    print(f"  {sr/1000:.1f}k {f0/1000:.0f}kHz (1x/4x): " + " | ".join(row))
