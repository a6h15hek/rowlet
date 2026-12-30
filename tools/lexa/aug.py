"""Puts every word into a real situation (room echo, colour of Rowlet's case, fan, talk before and after) and turns it into what the network sees.
usage: aug.py KIND PART PARTS [TIMES]   KIND: pos (computer voices), mine (the owner's voice), close (other words), talk, noise, own (the owner's other speech)"""
import sys, json, ctypes, numpy as np, time, os
from scipy.signal import fftconvolve, resample_poly, firwin2
kind, part, parts = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); times = int(sys.argv[4]) if len(sys.argv) > 4 else 1
FS = 16000; rng = np.random.default_rng(abs(hash(kind)) % 1000 * 0 + {"pos": 1, "mine": 2, "close": 3, "talk": 4, "noise": 5, "own": 6}[kind] * 100 + part)
MF = ctypes.CDLL("./mf.so"); MF.features.restype = ctypes.c_long; MF.features.argtypes = [ctypes.c_void_p, ctypes.c_long, ctypes.c_int, ctypes.c_void_p, ctypes.c_long]
def feats(b, step=10):
    m = len(b) // (step * 16) + 5; o = np.zeros((m, 40), np.float32); k = MF.features(b.ctypes.data, len(b), step, o.ctypes.data, m); return np.round(o[:k] / 0.0390625).astype(np.uint16)
talk = np.memmap("bank/talk.i16", np.int16, "r"); TI = json.load(open("bank/talk.json")); noise = np.memmap("bank/noise.i16", np.int16, "r"); NI = json.load(open("bank/noise.json"))
people = sorted({t[0] for t in TI}); HOLD = set(people[3::7]); TRAIN = [t for t in TI if t[0] not in HOLD]; TEST = [t for t in TI if t[0] in HOLD]     # 8 people are kept for the test
half = len(NI) - 51; NTR, NTE = NI[:half], NI[half:]
room = {k: v.astype(np.float32) for k, v in np.load("room.npz").items()}
RIR = np.load("rir.npy", allow_pickle=True) if os.path.exists("rir.npy") else None
# colour that Rowlet's case gives to a voice (measured, third octaves)
CF = np.array([100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300.]); CD = np.array([-8, 4, 9, 0, -3, 12, 4, -1, -9, -6, -5, -1, -2, 6, 4, 2, 0, 4, 6.])
fg = np.linspace(0, 8000, 257)
RES = np.load("resid.npy").astype(np.float32) if os.path.exists("resid.npy") else None
def colour():
    amt = rng.uniform(0, 1.2) if rng.random() < .75 else 0; walk = np.cumsum(rng.normal(0, 1.6, len(CF))); walk -= walk.mean(); d = amt * CD + rng.uniform(0, 1) * walk + rng.uniform(-3, 3) * np.log2(CF / 1000); g = np.interp(np.log2(np.maximum(fg, 60)), np.log2(CF), d); return firwin2(129, fg / 8000, 10 ** (g / 20))
def act(x): a = np.abs(x); m = a.max(); return np.sqrt(np.mean(x[a > .05 * m] ** 2)) + 1e-6 if m > 0 else 1e-6
def piece(bank, idx, n):
    i = idx[rng.integers(len(idx))]
    if i[2] <= n + 10: x = np.array(bank[i[1]:i[1] + i[2]], np.float32); return np.pad(x, (0, n - len(x))) if len(x) < n else x[:n]
    a = rng.integers(0, i[2] - n); return np.array(bank[i[1] + a:i[1] + a + n], np.float32)
def loop(x, n): a = rng.integers(0, x.shape[1] - 1); c = rng.integers(2); y = np.concatenate([x[c, a:], x[c]] + [x[c]] * (n // x.shape[1] + 1)); return y[:n]
def background(n, idx=None):
    u = rng.random(); idx = idx or NTR
    if RES is not None and rng.random() < .08: a = rng.integers(0, len(RES) - 1); y = np.concatenate([RES[a:]] + [RES] * (n // len(RES) + 1))[:n]; return y, rng.uniform(2, 20)     # what is left of its own voice after the echo remover
    if u < .22: y, lo, hi = loop(room["quiet1" if rng.random() < .6 else "quiet2"], n), 22, 45
    elif u < .47: y, lo, hi = loop(room["fan"], n), 0, 24
    elif u < .85: y, lo, hi = piece(noise, idx, n), -2, 25
    else: y, lo, hi = np.convolve(piece(talk, TRAIN, n), colour(), "same"), 2, 22
    return y, rng.uniform(lo, hi)
def scene(word, L=51200, mine=False, cmds=None):
    jit = int(rng.uniform(0, .25) * FS); end = L - jit; v = np.zeros(L + 12000, np.float32); w = word[-min(len(word), end - 1600):]; a = act(w)
    v[end - len(w):end] += w
    if rng.random() < .5:                                               # talk goes on right after the word
        s = end + int(rng.uniform(0, .12) * FS); x = (cmds[rng.integers(len(cmds))] if (cmds is not None and rng.random() < .5) else piece(talk, TRAIN, 9000)).astype(np.float32); x = x[:max(0, len(v) - s)]; v[s:s + len(x)] += x / act(x) * a * 10 ** (rng.uniform(-6, 4) / 20)
    if rng.random() < .25:                                              # or something was said before, mostly with a short pause in between
        e = end - len(w) - int((rng.uniform(.35, 1.4) if rng.random() < .85 else rng.uniform(.12, .35)) * FS)
        if e > 6000: n = min(e, int(rng.uniform(.6, 2.2) * FS)); x = piece(talk, TRAIN, n); v[e - n:e] += x / act(x) * a * 10 ** (rng.uniform(-9, 3) / 20)
    if mine:
        if rng.random() < .5: v = np.convolve(v, colour() if rng.random() < .3 else firwin2(65, [0, .1, .4, 1], 10 ** (rng.normal(0, 1.5, 4) / 20)), "same")
        if rng.random() < .25: h = RIR[rng.integers(len(RIR))]; v = fftconvolve(v, h[:2400] * .7)[:len(v)]
    else:
        if rng.random() < .8: h = RIR[rng.integers(len(RIR))]; v = fftconvolve(v, h)[:len(v)]
        if rng.random() < .85: v = np.convolve(v, colour(), "same")
    v = v[:L]; a = act(v[end - len(w):end]); b, snr = background(L); v = v + b / act(b) * a * 10 ** (-snr / 20) + rng.normal(0, 1, L) * a * 10 ** (rng.uniform(-60, -34) / 20)
    g = 10 ** rng.uniform(1.7, 3.85) / a; return np.clip(v * g, -32767, 32767).astype(np.int16)
def speed(x, r): return resample_poly(x, *{0: (1, 1), 1: (15, 16), 2: (16, 15), 3: (9, 10), 4: (10, 9), 5: (7, 8), 6: (8, 7)}[r]).astype(np.float32)
class Out:                                                                     # pieces go to the disk at once, so the memory stays small
    def __init__(s): s.f = open(f"feat/{kind}_{part}.u16", "wb"); s.n = []
    def append(s, a): s.f.write(a.tobytes()); s.n.append(len(a))
    def __len__(s): return len(s.n)
t = time.time(); out = Out(); lab = []
if kind in ("pos", "close"):
    F = "pos" if kind == "pos" else "neg"; C = []; who = []
    for p in (0, 1): z = np.load(f"{F}/{p}.npz"); q = np.concatenate([[0], np.cumsum(z["n"])]); xx = z["x"]; C += [xx[q[i]:q[i + 1]] for i in range(len(q) - 1)]; who += [f"{a[0]}{a[1]}" for a in json.load(open(f"{F}/{p}.json"))]
    N = [np.load(f"neg/{p}.npz") for p in (0, 1)] if os.path.exists("neg/1.npz") else []; cm = []
    for p, z in enumerate(N): q = np.concatenate([[0], np.cumsum(z["n"])]); xx = z["x"]; inf = json.load(open(f"neg/{p}.json")); from words import COMMANDS; S = set(COMMANDS); cm += [xx[q[i]:q[i + 1]] for i in range(len(inf)) if inf[i][2] in S]
    for i in range(part, len(C), parts):
        for r in range(times): x = speed(C[i].astype(np.float32), rng.integers(7) if rng.random() < .5 else 0); out.append(feats(scene(x, cmds=cm or None))); lab.append(who[i])
elif kind == "mine":
    z = np.load("words.npz"); ns = list(z["names"]); Ls = z["length"]; cm = None
    for i in range(part, len(ns), parts):
        for c in (0, 1):
            x = z["x_" + ns[i]][c].astype(np.float32); s, e = 1600 - 480, 1600 + int(Ls[i]) + 640; w = x[s:e].copy(); w[:160] *= np.linspace(0, 1, 160); w[-480:] *= np.linspace(1, 0, 480)
            for r in range(times): y = speed(w, rng.integers(7) if rng.random() < .6 else 0); out.append(feats(scene(y, mine=True))); lab.append(ns[i])
elif kind in ("talk", "talktest"): pass
if kind in ("talk", "noise", "own"):
    L = 30 * FS; test = part >= 100; idx = (TEST if test else TRAIN) if kind == "talk" else (NTE if test else NTR); idx = list(idx); np.random.default_rng(9).shuffle(idx); idx = idx[(part % 100)::parts]
    if kind == "own":
        z = {k: v.astype(np.float32) for k, v in np.load("other.npz").items()}
        for r in range(times):
            o = rng.permutation(list(z)); x = []; 
            for k in o: c = rng.integers(2); s = speed(z[k][c], rng.integers(7)); x += [s * 10 ** (rng.uniform(-8, 4) / 20), np.zeros(int(rng.uniform(.05, .5) * FS), np.float32)]
            x = np.concatenate(x)
            for a in range(0, len(x) - L // 2, L):
                y = x[a:a + L]; b, snr = background(len(y)); y = y + b / act(b) * act(y) * 10 ** (-snr / 20) + rng.normal(0, 1, len(y)) * act(y) * 10 ** (rng.uniform(-60, -36) / 20); out.append(feats(np.clip(y * 10 ** rng.uniform(1.7, 3.85) / act(y), -32767, 32767).astype(np.int16))); lab.append("own")
    else:
        bank = talk if kind == "talk" else noise
        for r in range(times):
            buf, n = [], 0; order = rng.permutation(len(idx))
            for j in order:
                who, a, m = idx[j]
                for q in range(a, a + m, L): s = np.array(bank[q:min(a + m, q + L)], np.float32); buf += [s, np.zeros(int(rng.uniform(.05, .6) * FS), np.float32)] if kind == "talk" else [s]; n += len(buf[-1]) + (len(buf[-2]) if kind == "talk" else 0)
                if n >= L or j == order[-1]:
                    y = np.concatenate(buf)[:L]; buf, n = [], 0
                    if len(y) < FS * 3: continue
                    if rng.random() < .8: y = fftconvolve(y, RIR[rng.integers(len(RIR))])[:len(y)]
                    if rng.random() < .85: y = np.convolve(y, colour(), "same")
                    if kind == "talk" or rng.random() < .3: b, snr = background(len(y), NTE if test else None); y = y + b / act(b) * act(y) * 10 ** (-snr / 20)
                    y = y + rng.normal(0, 1, len(y)) * act(y) * 10 ** (rng.uniform(-60, -36) / 20); out.append(feats(np.clip(y * 10 ** rng.uniform(1.7, 3.85) / act(y), -32767, 32767).astype(np.int16))); lab.append(who)
n = np.array(out.n); out.f.close(); np.save(f"feat/{kind}_{part}_n.npy", n); json.dump(lab, open(f"feat/{kind}_{part}.json", "w")); print(kind, part, len(out), "pieces, %.2f h, %.0f s" % (n.sum() / 360000, time.time() - t))
