"""Computer voices say whole sentences with "Lexa" as the last word, and the same kind of sentences that end with another word. usage: last.py PART PARTS"""
import sys, json, os, random, time, numpy as np, onnxruntime as ort
from scipy.signal import resample_poly
from piper import PiperVoice, SynthesisConfig
from words import *
part, parts = int(sys.argv[1]), int(sys.argv[2]); rng = random.Random(500 + part); np.random.seed(500 + part); os.makedirs("last", exist_ok=True)
V = {k: f"voices/vits-piper-{n}/{n}.onnx" for k, n in dict(r="en_US-libritts_r-medium", v="en_GB-vctk-medium", l="en_US-l2arctic-medium", a="en_US-arctic-medium", p="hi_IN-pratham-medium", y="hi_IN-priyamvada-medium", o="hi_IN-rohan-medium").items()}
S = json.load(open("sentences.json")); KEPT = set(S["tail_en"] + S["tail_hi"]); test = {(p[0], p[1]) for p in json.load(open(os.environ["PLAN"])) if p[0] in "rv"}      # kept back for the test
rooms = "light|fan|AC|television|home theatre|bedroom light|kitchen light|speaker|air conditioner|lamp".split("|"); arts = "Arijit Singh|Shreya Ghoshal|Jubin Nautiyal|A R Rahman|Kishore Kumar|Coldplay|Ed Sheeran|Atif Aslam|Lata Mangeshkar|Imagine Dragons".split("|"); nums = "ten|fifteen|twenty|twenty two|twenty four|thirty|forty|fifty|five|seven".split("|")
tpl = ["turn on the {r}", "turn off the {r}", "switch the {r} on", "switch the {r} off please", "make the {r} brighter", "set it to {n}", "volume {n}", "set the volume to {n} percent", "play something by {a}", "play a song by {a}", "I want to hear {a}", "can you turn off the {r}", "please switch on the {r}", "remind me in {n} minutes", "what is the temperature now", "how is the weather in Pune", "who is the prime minister of India", "read me the news", "stop it", "stop the music", "next one", "go back", "louder", "a bit quieter", "good night", "good morning", "how are you", "thank you", "what did you say", "tell me something interesting", "it is so hot", "I am cold", "I am bored", "search for a good restaurant near me", "open Chrome on the Mac", "close that window", "what is {n} plus {n}", "translate this into Hindi", "when is the next match", "is it going to rain today", "call it a day", "dim the lights", "play the same song again", "start the timer", "cancel the timer", "how long is it until dinner", "let us play a game", "sing something for me", "wake me up at {n}", "change the song"]
hin = HINDI if isinstance(HINDI, list) else HINDI.split("|"); hinc = ["गाना बदलो", "लाइट बंद करो", "पंखा चालू करो", "आवाज़ बढ़ाओ", "म्यूज़िक बंद करो", "मुझे एक जोक सुनाओ", "आज का दिन कैसा है", "ठंड लग रही है", "बहुत गर्मी है", "टीवी चालू करो", "रोमांटिक गाने लगाओ", "टाइमर बंद करो", "कल सुबह सात बजे उठाना", "क्या चल रहा है", "फिर से बजाओ", "एसी का तापमान कम करो", "थोड़ा और", "रुक जाओ", "मुझे नींद आ रही है", "समाचार सुनाओ"]
talk = [l.strip() for l in open("talk.txt") if 3 <= len(l.split()) <= 11]; cmds = [c for c in (COMMANDS if isinstance(COMMANDS, list) else COMMANDS.split("|"))]; close = CLOSE if isinstance(CLOSE, list) else CLOSE.split("|")
def en():
    while True:
        s = rng.choice(tpl).format(r=rng.choice(rooms), n=rng.choice(nums), a=rng.choice(arts)) if rng.random() < .6 else rng.choice(cmds) if rng.random() < .4 else rng.choice(talk).rstrip(".?!, ")
        if s not in KEPT: return s
def hi():
    while True:
        s = rng.choice(hinc + hin)
        if s not in KEPT: return s
ph, wt = list(LEXA), list(LEXA.values()); plan = {"pos": [], "neg": []}
def speakers(k): return json.load(open(V[k] + ".json"))["num_speakers"]
for k, a, b in (("r", 3, 1), ("v", 9, 4), ("l", 60, 30), ("a", 26, 12)):
    for s in range(speakers(k)):
        if (k, s) in test: continue
        m = 2 if k == "l" and s in (2, 9, 10, 19) else 1; plan["pos"] += [(k, s)] * (a * m); plan["neg"] += [(k, s)] * (b * m)
for k in "pyo": plan["pos"] += [(k, 0)] * 260; plan["neg"] += [(k, 0)] * 140
o = ort.SessionOptions(); o.intra_op_num_threads = 1; o.inter_op_num_threads = 1; t = time.time()
for kind in ("pos", "neg"):
    r2 = random.Random(9); P = plan[kind]; r2.shuffle(P); P = sorted(P[part::parts], key=lambda p: p[0]); cur = None; clips, info = [], []
    for n, (k, s) in enumerate(P):
        if k != cur: voice = PiperVoice.load(V[k]); voice.session = ort.InferenceSession(V[k], o, providers=["CPUExecutionProvider"]); cur = k; sr = voice.config.sample_rate; multi = voice.config.num_speakers > 1
        c = SynthesisConfig(speaker_id=s if multi else None, length_scale=rng.uniform(.8, 1.35), noise_scale=rng.uniform(.35, .9), noise_w_scale=rng.uniform(.4, 1.0), normalize_audio=True); h = k in "pyo"; text = hi() if h else en(); comma = "," if rng.random() < .3 else ""
        try:
            if kind == "neg": w = rng.choice(["", "", rng.choice(close)]) if not h else ""; x = np.concatenate([a.audio_float_array for a in voice.synthesize(f"{text}{comma if w else ''} {w}".strip() + ".", c)]); what = text + " " + w
            elif rng.random() < .35: x = np.concatenate([a.audio_float_array for a in voice.synthesize(f"{text}{comma} {rng.choice(LEXA_HI) if h else 'Lexa'}{rng.choice(['.', '.', '!', '?'])}", c)]); what = text + " Lexa"
            else:                                                          # with other ways to say the name, often without stress, as at the end of a sentence
                q = [p for g in voice.phonemize(text) for p in g]
                while q and q[-1] in ".?!,;: ": q.pop()
                nm = rng.choices(ph, wt)[0].rstrip(".?!"); u = rng.random(); nm = nm.replace("ˈ", "") if u < .3 else nm.replace("ˈ", "ˌ") if u < .55 else nm; q += list(comma) + [" "] + list(nm) + [rng.choice(".." + "?!")]; x = voice.phoneme_ids_to_audio(voice.phonemes_to_ids(q), c); what = text + " " + nm
            x = np.asarray(x[0] if isinstance(x, tuple) else x, np.float32)
        except Exception as e: print("skip", k, s, text[:40], repr(e)[:80]); continue
        x = resample_poly(x, 320, 441) if sr == 22050 else x; e = np.abs(x) > .02 * np.abs(x).max(); i, j = np.argmax(e), len(x) - np.argmax(e[::-1]); x = x[max(0, i - 160):j + 160]; x = x / (np.sqrt(np.mean(x[np.abs(x) > .05 * np.abs(x).max()] ** 2)) + 1e-9)
        if len(x) < 8000: continue
        clips.append((x * 2000).clip(-32767, 32767).astype(np.int16)); info.append((k, s, what))
        if n % 1000 == 999: print(kind, n + 1, "of", len(P), "%.0f s" % (time.time() - t), flush=True)
    np.savez(f"last/{kind}{part}.npz", x=np.concatenate(clips), n=np.array([len(c) for c in clips])); json.dump(info, open(f"last/{kind}{part}.json", "w"), ensure_ascii=False); print(kind, "done", len(clips), "clips, %.0f s" % (time.time() - t), flush=True)
