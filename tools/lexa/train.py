"""Trains the small network for the trigger word. usage: train.py OUT STEPS [with_mine: none|half|all] [START_WEIGHTS]"""
import sys, os, time, json, argparse, numpy as np
sys.path.insert(0, "mww"); os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"
import tensorflow as tf
from microwakeword import mixednet
OUT, STEPS, WITH = sys.argv[1], int(sys.argv[2]), (sys.argv[3] if len(sys.argv) > 3 else "half"); START = sys.argv[4] if len(sys.argv) > 4 else None; os.makedirs(OUT, exist_ok=True)
ARGS = json.load(open(os.environ.get("NET", "net.json"))); json.dump(ARGS, open(f"{OUT}/net.json", "w")); p = argparse.ArgumentParser(); mixednet.model_parameters(p); fl = p.parse_args(ARGS); drop = mixednet.spectrogram_slices_dropped(fl); L = drop + 3 * 17                     # the word may last up to about 2 s with all layers
rng = np.random.default_rng(11); B = 128
def bank(names):
    X, S, N, lab = [], [], [], []
    for n in names: X.append(np.memmap(f"feat/{n}.u16", np.uint16, "r").reshape(-1, 40) if os.path.exists(f"feat/{n}.u16") else np.load(f"feat/{n}.npy", mmap_mode="r")); N.append(np.load(f"feat/{n}_n.npy")); lab += json.load(open(f"feat/{n}.json")); S.append(np.full(len(N[-1]), len(X) - 1))
    st = [np.concatenate([[0], np.cumsum(k)[:-1]]) for k in N]; return dict(x=X, src=np.concatenate(S), start=np.concatenate(st), n=np.concatenate(N), lab=np.array(lab))
have = lambda k: sorted(f[:-6] for f in os.listdir("feat") if f.startswith(k + "_") and f.endswith("_n.npy") and int(f.split("_")[1]) < 100)
def sub(b, m): return dict(b, src=b["src"][m], start=b["start"][m], n=b["n"][m], lab=b["lab"][m])
def take(b, k, tail):                                              # tail: the end of the piece (words), else anywhere
    i = rng.integers(0, len(b["n"]), k); o = np.zeros((k, L, 40), np.float32)
    for q, j in enumerate(i): n = b["n"][j]; a = n - L if tail else rng.integers(0, max(1, n - L)); a = max(a, 0); s = b["start"][j]; v = b["x"][b["src"][j]][s + a:s + min(n, a + L)]; o[q, L - len(v):] = v
    return o * .0390625
pos = bank(have("pos")); close = bank(have("close")); talk = bank(have("talk")); noise = bank(have("noise")); own = bank(have("own")); mine = bank(have("mine"))
hard = None
if os.path.exists("feat/hard.npz"): z = np.load("feat/hard.npz"); hard = dict(x=talk["x"] + noise["x"] + close["x"], src=z["src"], start=z["start"], n=z["n"], lab=z["lab"])     # places where the last network was wrong
spk = np.unique(pos["lab"]); rng2 = np.random.default_rng(4); vs = set(rng2.choice(spk, len(spk) // 12, replace=False)); m = np.isin(pos["lab"], list(vs)); vpos, pos = sub(pos, m), sub(pos, ~m); m = np.isin(close["lab"], list(vs)); vclose, close = sub(close, m), sub(close, ~m)
num = np.array([int(l.split("_")[1]) for l in mine["lab"]]); hold = num % 2 == 1; vmine = sub(mine, hold); tmine = sub(mine, ~hold) if WITH == "half" else mine if WITH == "all" else None
print("training pieces: words %d (%d voices), other words %d, talk %.1f h, noise %.1f h, the owner's other speech %.1f h, the owner's words %s | kept back: %d words, %d other words, %d of the owner" % (len(pos["n"]), len(np.unique(pos["lab"])), len(close["n"]), talk["n"].sum() / 360000, noise["n"].sum() / 360000, own["n"].sum() / 360000, 0 if tmine is None else len(tmine["n"]), len(vpos["n"]), len(vclose["n"]), len(vmine["n"])), flush=True)
model = mixednet.model(fl, (L, 40), B); print("network: %d numbers, sees %d looks (%.2f s)" % (model.count_params(), L, L / 100), flush=True)
if START: model.load_weights(START)
mix = {"pos": 26, "mine": 14, "close": 26, "talk": 36, "noise": 12, "own": 14}
if hard is not None: mix = {"pos": 26, "mine": 14, "close": 20, "talk": 24, "noise": 10, "own": 8, "hard": 26}
if tmine is None: mix["pos"] += mix.pop("mine")
mix["talk"] += B - sum(mix.values()); y = np.concatenate([np.full(v, 1. if k in ("pos", "mine") else 0.) for k, v in mix.items()]).astype(np.float32)[:, None]; src = dict(pos=pos, mine=tmine, close=close, talk=talk, noise=noise, own=own, hard=hard)
opt = tf.keras.optimizers.Adam(1e-3); bce = tf.keras.losses.BinaryCrossentropy(reduction="none")
@tf.function(jit_compile=False)
def step(x, yy, w):
    with tf.GradientTape() as g: q = model(x, training=True); l = tf.reduce_mean(bce(yy, q) * w)
    v = model.trainable_variables; opt.apply_gradients(zip(g.gradient(l, v), v)); return l
@tf.function
def run(x): return model(x, training=False)
def pred(b, tail=True, k=2560):
    o = []; n = min(len(b["n"]), k) // B * B; idx = np.linspace(0, len(b["n"]) - 1, max(n, B)).astype(int)
    for a in range(0, len(idx), B):
        x = np.zeros((B, L, 40), np.float32)
        for q, j in enumerate(idx[a:a + B]): nn = b["n"][j]; s = b["start"][j]; v = b["x"][b["src"][j]][s + max(0, nn - L):s + nn]; x[q, L - len(v):] = v
        o.append(run(tf.constant(x * .0390625)).numpy()[:, 0])
    return np.concatenate(o)
ht = np.load("feat/talk_100.npy", mmap_mode="r"); hn = np.load("feat/talk_100_n.npy")
def alarms(k=26000):                                               # sliding over talk of people it never heard
    o = []; T = min(len(ht) - L, k * 12); at = np.arange(0, T, 12)[:k // B * B]
    for a in range(0, len(at) // B * B, B): o.append(run(tf.constant(np.stack([ht[i:i + L] for i in at[a:a + B]]).astype(np.float32) * .0390625)).numpy()[:, 0])
    p_ = np.concatenate(o); h = len(p_) * .12 / 3600; return p_, h
best = -1; t0 = time.time(); ls = []
for s in range(1, STEPS + 1):
    lr = 1e-3 if s < .55 * STEPS else 3e-4 if s < .85 * STEPS else 1e-4
    if s < 200: lr *= s / 200
    opt.learning_rate.assign(lr * (.5 if START else 1)); x = np.concatenate([take(src[k], v, k in ("pos", "mine", "close", "hard")) for k, v in mix.items()])
    for q in range(B):                                             # hide a stripe of time or tone now and then
        if rng.random() < .35: f = rng.integers(0, 36); x[q, :, f:f + rng.integers(1, 5)] = 0
        if rng.random() < .15: a = rng.integers(0, L - 12); x[q, a:a + rng.integers(2, 10)] = 0
    nw = np.interp(s / STEPS, [0, .3, .8], [1.5, 4, 9]); w = np.where(y[:, 0] > 0, 1., nw).astype(np.float32); ls.append(float(step(tf.constant(x), tf.constant(y), tf.constant(w))))
    if s % 1000 == 0 or s == STEPS:
        a, b, c = pred(vpos), pred(vclose), pred(vmine, k=4000); al, h = alarms(); th = max(.5, float(np.quantile(al, 1 - .6 * h / len(al))))     # limit at which talk gives about 0.6 pieces over it in an hour
        score = .35 * np.mean(a > th) + .65 * np.mean(c > th) - .5 * np.mean(b > th); keep = score > best; best = max(best, score)
        model.save_weights(f"{OUT}/last.weights.h5"); keep and model.save_weights(f"{OUT}/best.weights.h5")
        print("%5d  loss %.4f | over .5: computer voices %.1f %%, the owner's %.1f %%, other words %.1f %% | limit %.3f: %.1f %%, the owner's %.1f %%, other words %.2f %% | talk over .5: %d, .9: %d in %.1f h | %.0f s%s" % (s, np.mean(ls[-1000:]), 100 * np.mean(a > .5), 100 * np.mean(c > .5), 100 * np.mean(b > .5), th, 100 * np.mean(a > th), 100 * np.mean(c > th), 100 * np.mean(b > th), (al > .5).sum(), (al > .9).sum(), h, time.time() - t0, "  best" if keep else ""), flush=True)
