"""Build uint16 pymicro-features training banks in tools/feat/ strictly disjoint from eval.

Uses:
  - tools/synth/mac_{pos,neg}.npz & piper_{pos,neg}.npz (disjoint from test_plan.json & sentences.json)
  - ears/words.npz + ears/other.npz (my voice, stays strictly local)
  - ears/room.npz, ears/rir.npy, ears/resid.npy
  - tools/data/LibriSpeech (TRAIN speakers only, from tools/eval_cache/splits.json)
  - tools/data/genres (TRAIN tracks only, from tools/eval_cache/splits.json)
"""
import glob, json, os, time
from math import gcd
import numpy as np
import soundfile as sf
from scipy.signal import fftconvolve, firwin2, resample_poly
from pymicro_features import MicroFrontend

FS = 16000
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EARS = os.path.join(ROOT, "ears")
DATA = os.path.join(ROOT, "tools", "data")
SYNTH = os.path.join(ROOT, "tools", "synth")
FEAT = os.path.join(ROOT, "tools", "feat")
os.makedirs(FEAT, exist_ok=True)

CF = np.array([100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300.])
CD = np.array([-8, 4, 9, 0, -3, 12, 4, -1, -9, -6, -5, -1, -2, 6, 4, 2, 0, 4, 6.])
FG = np.linspace(0, 8000, 257)

def act(x):
    a = np.abs(x)
    m = a.max()
    if m <= 0:
        return 1e-6
    return float(np.sqrt(np.mean(x[a > 0.05 * m] ** 2)) + 1e-6)

def colour(rng):
    amt = rng.uniform(0.0, 1.2) if rng.random() < 0.75 else 0.0
    walk = np.cumsum(rng.normal(0, 1.5, len(CF)))
    walk -= walk.mean()
    d = amt * CD + rng.uniform(0, 0.9) * walk + rng.uniform(-3, 3) * np.log2(CF / 1000)
    g = np.interp(np.log2(np.maximum(FG, 60)), np.log2(CF), d)
    return firwin2(129, FG / 8000, 10 ** (g / 20))

def loop_noise(arr, n, rng):
    c = int(rng.integers(arr.shape[0]))
    a = int(rng.integers(0, arr.shape[1] - 1))
    return np.concatenate([arr[c, a:]] + [arr[c]] * (n // arr.shape[1] + 2))[:n].astype(np.float32)

def speed_warp(x, rng):
    choices = [(1, 1), (15, 16), (16, 15), (9, 10), (10, 9), (7, 8), (8, 7)]
    p, q = choices[int(rng.integers(len(choices)))]
    if p == 1 and q == 1:
        return x.astype(np.float32)
    return resample_poly(x, p, q).astype(np.float32)

def read_16k(path):
    a, sr = sf.read(path, dtype="float32")
    if a.ndim > 1:
        a = a[:, 0]
    if sr == 22050:
        a = resample_poly(a, 320, 441).astype(np.float32)
    elif sr != FS:
        g = gcd(FS, sr)
        a = resample_poly(a, FS // g, sr // g).astype(np.float32)
    return a

def mf_feats_u16(pcm16):
    fe = MicroFrontend()
    pcm16 = np.ascontiguousarray(pcm16, dtype=np.int16)
    raw = pcm16.tobytes()
    out = []
    i = 0
    while i + 320 <= len(raw):
        res = fe.process_samples(raw[i:i + 320])
        if res.features:
            out.append(res.features)
        if res.samples_read == 0:
            break
        i += res.samples_read * 2
    if not out:
        return np.zeros((0, 40), np.uint16)
    return np.round(np.array(out, dtype=np.float32) / 0.0390625).astype(np.uint16)

class Writer:
    def __init__(self, name):
        self.name = name
        self.f = open(os.path.join(FEAT, f"{name}.u16"), "wb")
        self.n = []
        self.lab = []

    def add(self, u16, label):
        if len(u16) == 0:
            return
        self.f.write(u16.tobytes())
        self.n.append(len(u16))
        self.lab.append(label)

    def close(self):
        self.f.close()
        np.save(os.path.join(FEAT, f"{self.name}_n.npy"), np.array(self.n, np.int32))
        json.dump(self.lab, open(os.path.join(FEAT, f"{self.name}.json"), "w"))
        hrs = sum(self.n) / 360000.0
        print(f"Wrote feat/{self.name}: {len(self.n)} pieces, {hrs:.2f} h", flush=True)

def load_splits():
    sp = json.load(open(os.path.join(ROOT, "tools", "eval_cache", "splits.json")))
    eval_spk = set(sp["eval_speakers"])
    eval_music = set(os.path.abspath(p) for p in sp["eval_music"])
    train_music = [p for p in sp["train_music"] if os.path.abspath(p) not in eval_music]
    train_talk = []
    for sub in ("dev-clean", "dev-other"):
        base = os.path.join(DATA, "LibriSpeech", sub)
        if not os.path.isdir(base):
            continue
        for spk in sorted(os.listdir(base)):
            if f"{sub}_{spk}" in eval_spk:
                continue
            p = os.path.join(base, spk)
            if os.path.isdir(p):
                train_talk.extend(sorted(glob.glob(os.path.join(p, "*", "*.flac"))))
    return train_talk, train_music

def main():
    t0 = time.time()
    rng = np.random.default_rng(4242)
    room = {k: v.astype(np.float32) for k, v in np.load(os.path.join(EARS, "room.npz")).items()}
    RIR = np.load(os.path.join(EARS, "rir.npy"), allow_pickle=True)
    RES = np.load(os.path.join(EARS, "resid.npy")).astype(np.float32)
    train_talk, train_music = load_splits()
    print(f"Train sources: talk={len(train_talk)} files, music={len(train_music)} tracks (strictly disjoint from eval)", flush=True)

    # Preload 80 train music tracks for positive background mixing
    music_pool = []
    for f in rng.choice(train_music, size=min(100, len(train_music)), replace=False):
        try:
            a = read_16k(str(f))
            if len(a) > FS * 5:
                music_pool.append(a / act(a))
        except Exception:
            pass
    print(f"Music pool loaded: {len(music_pool)} train tracks, {time.time()-t0:.1f}s", flush=True)

    # Load a small talk pool for trailing/leading speech interference
    talk_pool = []
    for f in rng.choice(train_talk, size=min(200, len(train_talk)), replace=False):
        try:
            a = read_16k(str(f))
            if len(a) > FS:
                talk_pool.append(a / act(a))
        except Exception:
            pass

    def bg_mix(L, after_end_idx=None, allow_duck=True):
        u = rng.random()
        if u < 0.22:
            b = loop_noise(room["quiet1" if rng.random() < 0.6 else "quiet2"], L, rng)
            snr = float(rng.uniform(22, 42))
        elif u < 0.52:
            b = loop_noise(room["fan"], L, rng)
            snr = float(rng.uniform(2, 22))
        elif u < 0.90:
            tr = music_pool[int(rng.integers(len(music_pool)))]
            if len(tr) <= L:
                b = np.tile(tr, L // len(tr) + 2)[:L].astype(np.float32)
            else:
                a = int(rng.integers(0, len(tr) - L))
                b = tr[a:a + L].copy()
            snr = float(rng.uniform(0, 15))
            # 35% of the time: music ducks/fades quiet 0.4s after the name!
            if allow_duck and after_end_idx is not None and rng.random() < 0.35:
                duck_at = min(L, after_end_idx + int(0.4 * FS))
                if duck_at < L:
                    fade = min(int(0.15 * FS), L - duck_at)
                    b[duck_at:duck_at + fade] *= np.linspace(1.0, 0.12, fade, dtype=np.float32)
                    b[duck_at + fade:] *= 0.12
        else:
            a = int(rng.integers(0, len(RES) - 1))
            b = np.concatenate([RES[a:]] + [RES] * (L // len(RES) + 2))[:L].astype(np.float32)
            snr = float(rng.uniform(2, 18))
        return b, snr

    def make_scene(word, L=52800, mine=False, goes_on=0.15, before=0.0, soft_tail=0.0):
        """Place word ending near L - jit (up to 0.25s tail after word, 0.35-0.8s room for ducking)."""
        jit = int(rng.uniform(0.05, 0.55 if rng.random() < 0.25 else 0.28) * FS)
        end = L - jit
        v = np.zeros(L + 8000, np.float32)
        w = word.astype(np.float32)
        w = w[-min(len(w), end - 1600):].copy()
        if soft_tail > 0 and len(w) > int(0.8 * FS) and rng.random() < soft_tail:
            # Simulate real end-of-sentence volume drop (-3 to -14 dB over the last ~0.45 s)
            att = 10.0 ** (-float(rng.uniform(3.0, 14.0)) / 20.0)
            tl = min(len(w) // 2, int(rng.uniform(0.32, 0.55) * FS))
            fade = min(int(0.08 * FS), tl)
            w[-tl:-tl + fade] *= np.linspace(1.0, att, fade, dtype=np.float32)
            w[-tl + fade:] *= att
        aw = act(w)
        v[end - len(w):end] += w
        if rng.random() < goes_on and talk_pool:
            s = end + int(rng.uniform(0.0, 0.14) * FS)
            x = talk_pool[int(rng.integers(len(talk_pool)))]
            x = x[:max(0, len(v) - s)]
            v[s:s + len(x)] += x * aw * 10 ** (float(rng.uniform(-8, 4)) / 20.0)
        if rng.random() < before and talk_pool:
            e = end - len(w) - int(rng.uniform(0.0, 0.15) * FS)
            if e > 6000:
                x = talk_pool[int(rng.integers(len(talk_pool)))]
                n = min(e, len(x), int(rng.uniform(0.6, 2.2) * FS))
                v[e - n:e] += x[:n] * aw * 10 ** (float(rng.uniform(-6, 4)) / 20.0)
        if mine:
            if rng.random() < 0.5:
                v = np.convolve(v, colour(rng) if rng.random() < 0.35 else firwin2(65, [0, 0.1, 0.4, 1], 10 ** (rng.normal(0, 1.5, 4) / 20)), "same").astype(np.float32)
            if rng.random() < 0.3:
                h = RIR[int(rng.integers(len(RIR)))]
                v = fftconvolve(v, h[:2400] * 0.7)[:len(v)].astype(np.float32)
        else:
            if rng.random() < 0.85:
                h = RIR[int(rng.integers(len(RIR)))]
                v = fftconvolve(v, h)[:len(v)].astype(np.float32)
            if rng.random() < 0.85:
                v = np.convolve(v, colour(rng), "same").astype(np.float32)
        v = v[:L]
        a = act(v[max(0, end - len(w)):end])
        b, snr = bg_mix(L, after_end_idx=end, allow_duck=True)
        v = v + b / act(b) * a * 10 ** (-snr / 20.0)
        v += rng.normal(0, 1, L).astype(np.float32) * a * 10 ** (float(rng.uniform(-58, -36)) / 20.0)
        g = 10 ** float(rng.uniform(2.0, 3.85)) / a
        return np.clip(v * g, -32767, 32767).astype(np.int16)

    # 1. POS (macOS Indian + Piper speaker-disjoint)
    wp = Writer("pos_0")
    for prefix, times in (("mac_pos", 5), ("piper_pos", 4)):
        npz_p = os.path.join(SYNTH, f"{prefix}.npz")
        if not os.path.exists(npz_p):
            continue
        z = np.load(npz_p)
        xx, nn = z["x"], z["n"]
        off = np.concatenate([[0], np.cumsum(nn)])
        info = json.load(open(os.path.join(SYNTH, f"{prefix}.json")))
        for i in range(len(nn)):
            raw = xx[off[i]:off[i + 1]].astype(np.float32)
            for _ in range(times):
                x = speed_warp(raw, rng) if rng.random() < 0.55 else raw
                wp.add(mf_feats_u16(make_scene(x, goes_on=0.10, before=0.05, soft_tail=0.35)), info[i][0])
    wp.close()

    # 2. MINE (my 61 words glued tightly behind my other speech)
    wm = Writer("mine_0")
    wz = np.load(os.path.join(EARS, "words.npz"))
    ns = [str(s) for s in wz["names"]]
    Ls = wz["length"]
    oz = {k: v.astype(np.float32) for k, v in np.load(os.path.join(EARS, "other.npz")).items()}
    okeys = sorted(oz.keys())
    def cut_in_speech(x, n):
        e = np.sqrt(np.convolve(x ** 2, np.ones(800) / 800, "same"))
        m = np.where(e > 0.35 * np.quantile(e, 0.95))[0]
        m = m[m > 4000]
        b = int(m[int(rng.integers(len(m)))]) if len(m) else len(x)
        return x[max(0, b - n):b]
    for i, nm in enumerate(ns):
        for c in (0, 1):
            x = wz["x_" + nm][c].astype(np.float32)
            s0, e0 = max(0, 1600 - 240), min(len(x), 1600 + int(Ls[i]) + 640)
            w = x[s0:e0].copy()
            if len(w) > 160: w[:120] *= np.linspace(0, 1, 120)
            if len(w) > 500: w[-480:] *= np.linspace(1, 0, 480)
            for _ in range(28):
                sp = rng.random() < 0.65
                y = speed_warp(w, rng) if sp else w
                # 85% glued right behind my other speech (-30ms..+120ms), 15% short pause (120..500ms)
                u = cut_in_speech(oz[okeys[int(rng.integers(len(okeys)))]][c], int(rng.uniform(0.6, 2.3) * FS))
                if sp: u = speed_warp(u, rng)
                # Name level 0 to 20 dB BELOW sentence (real end-of-sentence drop!)
                drop_db = float(rng.uniform(0.0, 20.0)) if rng.random() < 0.85 else float(rng.uniform(-2.0, 0.0))
                u = u / act(u) * act(y) * 10 ** (drop_db / 20.0)
                if len(u) > 140: u[-120:] *= np.linspace(1, 0, 120)
                gap = float(rng.uniform(-0.03, 0.06) if rng.random() < 0.80 else rng.uniform(0.06, 0.40))
                k = int(gap * FS)
                if k >= 0:
                    v = np.zeros(len(u) + k + len(y), np.float32)
                    v[:len(u)] += u
                    v[len(u) + k:] += y
                else:
                    ov = min(-k, len(u), len(y))
                    v = np.zeros(len(u) + len(y) - ov, np.float32)
                    v[:len(u)] += u
                    v[len(u) - ov:] += y
                wm.add(mf_feats_u16(make_scene(v, mine=True, goes_on=0.10, before=0.0)), nm)
    wm.close()

    # 2b. ENDS_POS (my verified cut-out 'Lexa' from ../room/ends/2..25.raw, labeled by EXACT file number!)
    # Strictly filtered per CV fold inside train_ear.py so NO copy of any held-out file enters training.
    ends_dir = os.path.normpath(os.path.join(ROOT, "..", "room", "ends"))
    cuts_meta_p = os.path.join(ROOT, "tools", "cuts_meta.json")
    if os.path.exists(cuts_meta_p) and os.path.isdir(ends_dir):
        cuts_meta = json.load(open(cuts_meta_p))
        # Load clean verified cuts: 2..21 (all verified >=0.95 behind silence) + 22, 23, 25 (verified music cuts)
        clean_ids = [n for n in range(2, 22)] + [22, 23, 25]
        # Override music cut starts to verified best windows
        override = {22: (3.14, 3.74), 23: (1.22, 1.82), 25: (2.16, 2.71)}
        we = Writer("ends_pos")
        for n in clean_ids:
            rp = os.path.join(ends_dir, f"{n}.raw")
            if not os.path.exists(rp) or str(n) not in cuts_meta:
                continue
            raw_full = np.fromfile(rp, dtype=np.int16).astype(np.float32)
            cs, ce = override.get(n, (cuts_meta[str(n)]["start"], cuts_meta[str(n)]["end"]))
            w = raw_full[int(cs * FS):int(ce * FS)].copy()
            if len(w) < 3200:
                continue
            if len(w) > 160: w[:120] *= np.linspace(0, 1, 120)
            if len(w) > 480: w[-400:] *= np.linspace(1, 0, 400)
            # 80 augmented copies per cut-out file: half behind my other.npz, half behind computer speech
            for ci in range(80):
                # Speed warp (include slightly faster/shorter & slower like natural speech)
                sp_choices = [(1, 1), (11, 12), (10, 11), (9, 10), (12, 11), (11, 10), (10, 9), (8, 9)]
                p, q = sp_choices[int(rng.integers(len(sp_choices)))]
                y = w if (p == 1 and q == 1) else resample_poly(w, p, q).astype(np.float32)
                if ci < 40:
                    # Behind my own other speech
                    ok = okeys[int(rng.integers(len(okeys)))]
                    u = cut_in_speech(oz[ok][int(rng.integers(2))], int(rng.uniform(0.7, 2.3) * FS))
                else:
                    # Behind computer sentence (LibriSpeech train talk pool, strictly disjoint from eval!)
                    tr_t = talk_pool[int(rng.integers(len(talk_pool)))]
                    u = cut_in_speech(tr_t, int(rng.uniform(0.7, 2.3) * FS))
                if len(u) < 3200:
                    continue
                # Name level 0 to 20 dB BELOW the sentence!
                drop_db = float(rng.uniform(0.0, 20.0))
                u = u / act(u) * act(y) * 10 ** (drop_db / 20.0)
                if len(u) > 140: u[-120:] *= np.linspace(1, 0, 120)
                # Mostly tightly glued (-30 ms to +40 ms), sometimes short gap
                gap = float(rng.uniform(-0.03, 0.04) if rng.random() < 0.85 else rng.uniform(0.04, 0.22))
                k = int(gap * FS)
                if k >= 0:
                    v = np.zeros(len(u) + k + len(y), np.float32)
                    v[:len(u)] += u
                    v[len(u) + k:] += y
                else:
                    ov = min(-k, len(u), len(y))
                    v = np.zeros(len(u) + len(y) - ov, np.float32)
                    v[:len(u)] += u
                    v[len(u) - ov:] += y
                # Label is exact integer file number so folds exclude ALL copies cleanly!
                we.add(mf_feats_u16(make_scene(v, mine=True, goes_on=0.05, before=0.0)), str(n))
        we.close()

    # 3. CLOSE negatives (macOS + Piper confusable end-of-sentence)
    wc = Writer("close_0")
    for prefix, times in (("mac_neg", 4), ("piper_neg", 3)):
        npz_p = os.path.join(SYNTH, f"{prefix}.npz")
        if not os.path.exists(npz_p):
            continue
        z = np.load(npz_p)
        xx, nn = z["x"], z["n"]
        off = np.concatenate([[0], np.cumsum(nn)])
        info = json.load(open(os.path.join(SYNTH, f"{prefix}.json")))
        for i in range(len(nn)):
            raw = xx[off[i]:off[i + 1]].astype(np.float32)
            for _ in range(times):
                x = speed_warp(raw, rng) if rng.random() < 0.5 else raw
                wc.add(mf_feats_u16(make_scene(x, goes_on=0.25, before=0.10)), info[i][0])
    wc.close()

    # 4. TALK stream (LibriSpeech TRAIN speakers only, ~3.5 h)
    wt = Writer("talk_0")
    CHUNK = 30 * FS
    order = rng.permutation(len(train_talk))
    buf, bn, total = [], 0, 0
    for idx in order:
        try: a = read_16k(train_talk[idx])
        except Exception: continue
        if len(a) < FS: continue
        buf.extend([a / act(a), np.zeros(int(rng.uniform(0.05, 0.5) * FS), np.float32)])
        bn += len(buf[-1]) + len(buf[-2])
        if bn >= CHUNK:
            seg = np.concatenate(buf)[:CHUNK]
            buf, bn = [], 0
            seg = fftconvolve(seg, RIR[int(rng.integers(len(RIR)))])[:CHUNK].astype(np.float32)
            seg = np.convolve(seg, colour(rng), "same").astype(np.float32)
            b, snr = bg_mix(CHUNK, allow_duck=False)
            seg = seg + b / act(b) * act(seg) * 10 ** (-snr / 20.0)
            g = 10 ** float(rng.uniform(2.0, 3.85)) / act(seg)
            wt.add(mf_feats_u16(np.clip(seg * g, -32767, 32767).astype(np.int16)), "talk")
            total += CHUNK
            if total >= 3.5 * 3600 * FS:
                break
    wt.close()

    # 5. MUSIC stream (GTZAN TRAIN tracks only, ~3.0 h)
    wmu = Writer("music_0")
    order = rng.permutation(len(train_music))
    total = 0
    for idx in order:
        try: a = read_16k(train_music[idx])
        except Exception: continue
        if len(a) < 5 * FS: continue
        a = a / act(a)
        seg = fftconvolve(a, RIR[int(rng.integers(len(RIR)))])[:len(a)].astype(np.float32)
        seg = np.convolve(seg, colour(rng), "same").astype(np.float32)
        if rng.random() < 0.3:
            b = loop_noise(room["quiet1"], len(seg), rng)
            seg = seg + b / act(b) * act(seg) * 10 ** (-float(rng.uniform(20, 35)) / 20.0)
        g = 10 ** float(rng.uniform(2.0, 3.85)) / act(seg)
        wmu.add(mf_feats_u16(np.clip(seg * g, -32767, 32767).astype(np.int16)), "music")
        total += len(seg)
        if total >= 3.0 * 3600 * FS:
            break
    wmu.close()

    # 6. OWN stream (my other.npz, augmented)
    wo = Writer("own_0")
    for _ in range(18):
        perm = rng.permutation(okeys)
        parts = []
        for k in perm:
            c = int(rng.integers(2))
            s = speed_warp(oz[k][c], rng)
            parts.extend([s / act(s) * 10 ** (float(rng.uniform(-6, 4)) / 20.0), np.zeros(int(rng.uniform(0.05, 0.45) * FS), np.float32)])
        x = np.concatenate(parts)
        for a in range(0, len(x) - CHUNK // 2, CHUNK):
            y = x[a:a + CHUNK]
            b, snr = bg_mix(len(y), allow_duck=False)
            y = y + b / act(b) * act(y) * 10 ** (-snr / 20.0)
            g = 10 ** float(rng.uniform(2.0, 3.85)) / act(y)
            wo.add(mf_feats_u16(np.clip(y * g, -32767, 32767).astype(np.int16)), "own")
    wo.close()
    print(f"ALL FEATS BUILT in {time.time()-t0:.1f}s", flush=True)

if __name__ == "__main__":
    main()
