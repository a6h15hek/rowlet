"""Runs the small program file like the chip does (streaming) over real recordings of the owner and over hours of talk. usage: stream.py FILE.tflite"""
import sys, ctypes, json, numpy as np, time
from ai_edge_litert.interpreter import Interpreter
MF = ctypes.CDLL("./mf.so"); MF.features.restype = ctypes.c_long; MF.features.argtypes = [ctypes.c_void_p, ctypes.c_long, ctypes.c_int, ctypes.c_void_p, ctypes.c_long]
def feats(b, step=10):
    b = np.ascontiguousarray(b, np.int16); m = len(b) // (step * 16) + 5; o = np.zeros((m, 40), np.float32); k = MF.features(b.ctypes.data, len(b), step, o.ctypes.data, m); return o[:k]
class Net:
    def __init__(s, f):
        s.i = Interpreter(model_path=f, num_threads=1); s.i.allocate_tensors(); s.a = s.i.get_input_details()[0]; s.b = s.i.get_output_details()[0]; s.sc, s.zp = s.a["quantization"]; s.st = s.a["shape"][1]
    def run(s, x, reset=True):                                     # x: looks x 40 (float); returns one probability (0..255) for every 3 looks
        if reset: s.i.reset_all_variables()
        q = np.clip(np.round(x / s.sc + s.zp), -128, 127).astype(np.int8); n = len(q) // s.st; o = np.zeros(n, np.uint8); I = s.i; ai, bi = s.a["index"], s.b["index"]
        for k in range(n): I.set_tensor(ai, q[None, k * s.st:(k + 1) * s.st]); I.invoke(); o[k] = I.get_tensor(bi)[0, 0]
        return o
def mean(p, w): c = np.cumsum(np.concatenate([np.zeros(w), p.astype(np.float64)])); return (c[w:] - c[:-w]) / w / 255
def hits(m, th, dead=33):                                          # places where it rings, at most once a second
    o = []; i = 0; up = np.where(m > th)[0]; last = -999
    for k in up:
        if k - last > dead: o.append(k)
        last = k
    return o
if __name__ == "__main__":
    net = Net(sys.argv[1]); t = time.time(); z = np.load("words.npz"); D = {}
    names = [str(n) for n in z["names"]]
    # every word in its own second of room sound: 1 s of the same room before it
    P = {}
    for n in names: x = z["x_" + n][0]; P[n] = net.run(feats(np.concatenate([x[:4000]] * 4 + [x])))
    print("time for one look on this computer: %.0f us" % (1e6 * (time.time() - t) / sum(len(p) for p in P.values())))
    talk = np.load("feat/talk_100.npy", mmap_mode="r"); T = net.run(talk[:].astype(np.float32) * .0390625); h = len(talk) / 360000
    nz = np.load("feat/noise_100.npy", mmap_mode="r"); N = net.run(nz[:].astype(np.float32) * .0390625); hn = len(nz) / 360000
    oth = np.load("other.npz"); O = {k: net.run(feats(oth[k][0])) for k in oth.files if not k.startswith("cmd")}
    np.savez(sys.argv[1].replace(".tflite", "_p.npz"), talk=T, noise=N, **{"w_" + k: v for k, v in P.items()}, **{"o_" + k: v for k, v in O.items()})
    kinds = ["near", "usual", "vary", "soft", "far", "fan", "sentence"]
    for w in (3, 4, 5, 6, 8):
        print("window", w)
        for th in (.3, .4, .5, .6, .7, .8, .9):
            r = {k: [max(mean(P[n], w)[20:]) > th for n in names if n.startswith(k)] for k in kinds}; a = sum(map(sum, r.values())); odd = [max(mean(P[n], w)[20:]) > th for n in names if int(n.split("_")[1]) % 2]
            print("  limit %.2f: the owner's words %2d of %d (kept back %d of %d; %s) | wrong: talk %.2f an hour, noise %.2f an hour, the owner's other speech %d" % (th, a, len(names), sum(odd), len(odd), " ".join(f"{k} {sum(v)}/{len(v)}" for k, v in r.items()), len(hits(mean(T, w), th)) / h, len(hits(mean(N, w), th)) / hn, sum(len(hits(mean(v, w), th)) for v in O.values())))
