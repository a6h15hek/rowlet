"""collects the real recordings (talk by 58 people, everyday noises) into plain files, 16 kHz, 16 bit"""
import glob, io, os, json, subprocess, numpy as np, soundfile as sf
from scipy.signal import resample_poly
TK = os.environ.get("TALK", "talk/"); FS = 16000                                # where the free recordings of talk and noise are
def fix(a, sr): a = a if a.ndim == 1 else a[:, 0]; a = resample_poly(a, FS, sr) if sr != FS else a; return a
def norm(a, r=2000): m = np.abs(a); v = np.sqrt(np.mean(a[m > .05 * m.max()] ** 2)) + 1e-9; return np.clip(a / v * r, -32767, 32767).astype(np.int16)
names = [l.strip() for l in open(TK + "rest.txt")]; oids = [l.strip() for l in open(TK + "oids2.txt")]; print(len(names), len(oids))
g = subprocess.Popen(["git", "cat-file", "--batch"], cwd=TK + "rec", stdin=subprocess.PIPE, stdout=subprocess.PIPE); out = open("bank/talk.i16", "wb"); idx = []; pos = 0
for n, o in zip(names, oids):
    g.stdin.write((o + "\n").encode()); g.stdin.flush(); h = g.stdout.readline().split()
    if h[1] != b"blob": continue
    k = int(h[2]); d = g.stdout.read(k); g.stdout.read(1); a, sr = sf.read(io.BytesIO(d)); a = norm(fix(a, sr)); out.write(a.tobytes()); idx.append((os.path.basename(n).split("_")[0], pos, len(a))); pos += len(a)
for f in sorted(glob.glob(TK + "snsd/clean_train/*.wav")): a, sr = sf.read(f); a = norm(fix(a, sr)); out.write(a.tobytes()); idx.append((os.path.basename(f).split("_")[0], pos, len(a))); pos += len(a)
json.dump(idx, open("bank/talk.json", "w")); print("talk %.2f h, %d files, %d people" % (pos / FS / 3600, len(idx), len({i[0] for i in idx})))
out = open("bank/noise.i16", "wb"); idx = []; pos = 0
for f in sorted(glob.glob(TK + "snsd/noise_train/*.wav") + glob.glob(TK + "snsd/noise_test/*.wav")): a, sr = sf.read(f); a = norm(fix(a, sr)); out.write(a.tobytes()); idx.append((os.path.basename(f), pos, len(a))); pos += len(a)
json.dump(idx, open("bank/noise.json", "w")); print("noise %.2f h, %d files" % (pos / FS / 3600, len(idx)))
