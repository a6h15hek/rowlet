"""Finds the places in the training talk, noise and other words where a network rings although nobody said the word. usage: hard.py FILE.tflite [LIMIT]"""
import sys, os, json, numpy as np, time
from stream import Net, mean
net = Net(sys.argv[1]); lim = float(sys.argv[2]) if len(sys.argv) > 2 else .25; t0 = time.time(); rng = np.random.default_rng(3)
have = lambda k: sorted(f[:-6] for f in os.listdir("feat") if f.startswith(k + "_") and f.endswith("_n.npy") and int(f.split("_")[1]) < 100)
src, start, nn, lab = [], [], [], []; k = 0; L = 205
for kind in ("talk", "noise", "close"):
    for n in have(kind):
        x = np.memmap(f"feat/{n}.u16", np.uint16, "r").reshape(-1, 40) if os.path.exists(f"feat/{n}.u16") else np.load(f"feat/{n}.npy", mmap_mode="r"); N = np.load(f"feat/{n}_n.npy"); S = np.concatenate([[0], np.cumsum(N)[:-1]]); c = 0
        if kind == "close": # each piece on its own
            for i in range(0, len(N)):
                p = net.run(x[S[i]:S[i] + N[i]].astype(np.float32) * .0390625); m = mean(p, 3); m[:20] = 0; e = int(np.argmax(m))
                if m[e] > max(lim, .85): z = min(N[i], (e + 1) * 3 + int(rng.integers(0, 12))); src.append(k); start.append(S[i]); nn.append(z); lab.append(kind); c += 1
        else:
            for a in range(0, len(x), 360000):
                y = x[a:a + 360000 + 300]; p = net.run(np.asarray(y, np.float32) * .0390625); m = mean(p, 3); up = np.where(m > lim)[0]; last = -99
                for u in up:
                    if u - last > 15:
                        w = m[u:u + 15]; e = u + int(np.argmax(w)); z = (e + 1) * 3
                        for j in (0, int(rng.integers(3, 14))):
                            q = min(z + j, len(y)); 
                            if q >= L: src.append(k); start.append(a + q - L); nn.append(L); lab.append(kind)
                        c += 1
                    last = u
        print(n, c, "places in %.1f h, %.0f s" % (len(x) / 360000, time.time() - t0), flush=True); k += 1
np.savez("feat/hard.npz", src=np.array(src), start=np.array(start), n=np.array(nn), lab=np.array(lab)); print(len(src), "hard pieces")
