"""Computer voices say "Lexa" in many ways, and thousands of other things. usage: tts.py pos|neg PART PARTS"""
import sys, json, os, random, glob, numpy as np, onnxruntime as ort, soundfile as sf
from scipy.signal import resample_poly
from piper import PiperVoice, SynthesisConfig
from words import *
kind, part, parts = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); rng = random.Random(77 + part + (1000 if kind == "neg" else 0)); np.random.seed(77 + part)
V = {k: f"voices/vits-piper-{n}/{n}.onnx" for k, n in dict(r="en_US-libritts_r-medium", h="en_US-libritts-high", v="en_GB-vctk-medium", l="en_US-l2arctic-medium", a="en_US-arctic-medium", p="hi_IN-pratham-medium", y="hi_IN-priyamvada-medium", o="hi_IN-rohan-medium").items()}
talk = [l.strip() for l in open("talk.txt")] if os.path.exists("talk.txt") else []
plan = []
def speakers(k): return json.load(open(V[k] + ".json"))["num_speakers"]
if kind == "pos":
    ph, w = list(LEXA), list(LEXA.values())
    for k, times in (("r", 6), ("h", 2), ("v", 8), ("l", 40), ("a", 25)):
        for s in range(speakers(k)):
            for _ in range(times * (2 if (k == "l" and s in (2, 9, 10, 19)) else 1)): plan.append((k, s, "ph", rng.choices(ph, w)[0]))
    for k in "pyo":
        for _ in range(110): plan.append((k, 0, "txt", rng.choice(LEXA_HI)))
        for _ in range(60): plan.append((k, 0, "ph", rng.choices(ph, w)[0]))
else:
    for k, times in (("r", 4), ("v", 5), ("l", 25), ("a", 18)):
        for s in range(speakers(k)):
            for _ in range(times): u = rng.random(); plan.append((k, s, "txt", rng.choice(CLOSE) if u < .5 else rng.choice(COMMANDS) if u < .62 else rng.choice(talk)))
    for k in "pyo":
        for _ in range(260): plan.append((k, 0, "txt", rng.choice(HINDI)))
rng2 = random.Random(5); rng2.shuffle(plan); plan = [p for i, p in enumerate(plan) if i % parts == part]; plan.sort(key=lambda p: p[0])
o = ort.SessionOptions(); o.intra_op_num_threads = 1; o.inter_op_num_threads = 1; cur = None; clips, info = [], []
import time; t = time.time()
for n, (k, s, how, what) in enumerate(plan):
    if k != cur: voice = PiperVoice.load(V[k]); voice.session = ort.InferenceSession(V[k], o, providers=["CPUExecutionProvider"]); cur = k; sr = voice.config.sample_rate; multi = voice.config.num_speakers > 1
    c = SynthesisConfig(speaker_id=s if multi else None, length_scale=rng.uniform(.8, 1.7) if how == "ph" or kind == "pos" else rng.uniform(.75, 1.35), noise_scale=rng.uniform(.35, .95), noise_w_scale=rng.uniform(.4, 1.0), normalize_audio=True)
    try:
        x = voice.phoneme_ids_to_audio(voice.phonemes_to_ids(list(what)), c) if how == "ph" else np.concatenate([a.audio_float_array for a in voice.synthesize(what, c)]); x = np.asarray(x[0] if isinstance(x, tuple) else x, np.float32)
    except Exception as e: print("skip", k, s, what, repr(e)[:80]); continue
    x = resample_poly(x, 320, 441) if sr == 22050 else x; e = np.abs(x) > .02 * np.abs(x).max(); i, j = np.argmax(e), len(x) - np.argmax(e[::-1]); x = x[max(0, i - 160):j + 160]; x = x / (np.sqrt(np.mean(x[np.abs(x) > .05 * np.abs(x).max()] ** 2)) + 1e-9)
    if len(x) < 2400: continue
    clips.append((x * 2000).clip(-32767, 32767).astype(np.int16)); info.append((k, s, what))
    if n % 500 == 499: print(n + 1, "of", len(plan), "%.0f s" % (time.time() - t), flush=True)
L = np.array([len(c) for c in clips]); np.savez(f"{kind}/{part}.npz", x=np.concatenate(clips), n=L); json.dump(info, open(f"{kind}/{part}.json", "w"), ensure_ascii=False); print("done", len(clips), "clips, %.0f s of sound, middle length %.2f s, took %.0f s" % (L.sum() / 16000, np.median(L) / 16000, time.time() - t))
