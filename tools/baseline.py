import numpy as np, kiln_py as K
np.set_printoptions(precision=1, suppress=True)
print("Latency per OS stage:", [ (lambda e: (K.lib.kiln_latency(e), K.lib.kiln_destroy(e))[0])(K.lib.kiln_create(48000,512,s)) for s in range(4)])
for s, name in enumerate(K.STYLES):
    row = []
    for d in [0, 2.5, 5, 7.5, 10]:
        H, thd = K.harmonics(s, d)
        row.append(thd*100)
    H5, _ = K.harmonics(s, 5)
    hd = K.harmonic_db(H5)
    g = K.gain_at(s, [20, 100, 1000, 10000, 16000, 20000], drive=0)
    print(f"{name:8s} THD% d0..10: {np.array(row)}  | d5 H2..H5 dB: {hd[1:5]}  | resp(rel 1k) 20,100,10k,16k,20k: {g[[0,1,3,4,5]]-g[2]}  gain1k {g[2]:.1f}")
