"""600 small rooms: how a voice reaches a microphone on a table"""
import numpy as np, pyroomacoustics as pra
rng = np.random.default_rng(3); H = []
while len(H) < 600:
    d = [rng.uniform(2.6, 6), rng.uniform(2.3, 4.6), rng.uniform(2.5, 3.1)]; rt = rng.uniform(.2, .65)
    try: e, mo = pra.inverse_sabine(rt, d)
    except Exception: continue
    r = pra.ShoeBox(d, fs=16000, materials=pra.Material(e), max_order=min(mo, 14)); m = np.array([rng.uniform(.25, d[0] - .25), rng.uniform(.25, d[1] - .25), rng.uniform(.4, 1.5)])
    for _ in range(3):
        s = np.array([rng.uniform(.3, d[0] - .3), rng.uniform(.3, d[1] - .3), rng.uniform(.6, 1.8)])
        if np.linalg.norm(s - m) > .4: r.add_source(s)
    if not r.sources: continue
    r.add_microphone(m); r.compute_rir()
    for h in r.rir[0]: k = np.argmax(np.abs(h)); h = np.asarray(h[max(0, k - 24):k + 9000], np.float32); H.append(h / np.sqrt((h ** 2).sum()))
o = np.empty(len(H), object); o[:] = H; np.save("rir.npy", o, allow_pickle=True); print(len(H), "room echoes")
