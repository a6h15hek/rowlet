"""Synthesize end-of-sentence & glued 'Lexa' positives and close negatives with Piper voices.
STRICTLY excludes ALL (voice, speaker) pairs in ears/test_plan.json AND test sentences in ears/sentences.json.
"""
import json, os, random, sys, time
import numpy as np
import onnxruntime as ort
from scipy.signal import resample_poly
from piper import PiperVoice, SynthesisConfig

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EARS = os.path.join(ROOT, "ears")
VOICES = os.path.join(ROOT, "tools", "voices")
OUT = os.path.join(ROOT, "tools", "synth")
os.makedirs(OUT, exist_ok=True)
sys.path.insert(0, EARS)
import words as W

S = json.load(open(os.path.join(EARS, "sentences.json")))
KEPT = {s.lower().strip() for s in S["tail_en"] + S["tail_hi"] + S["talk"]}
TEST_PLAN = json.load(open(os.path.join(EARS, "test_plan.json")))
# STRICTLY exclude every (voice, speaker) in test_plan.json!
TEST_SPK = {(p[0], int(p[1])) for p in TEST_PLAN}
print(f"Excluding {len(TEST_SPK)} test (voice, speaker) pairs from Piper training", flush=True)

V_MAP = {
    k: os.path.join(VOICES, f"vits-piper-{n}", f"{n}.onnx")
    for k, n in dict(
        r="en_US-libritts_r-medium",
        v="en_GB-vctk-medium",
        l="en_US-l2arctic-medium",
        a="en_US-arctic-medium",
    ).items()
}
# Note: Hindi single-speaker Piper voices (p, y, o) are in test_plan.json, so we EXCLUDE them
# completely and rely on macOS Lekha (hi_IN) + Aman/Rishi/Tara (en_IN) + remaining l2arctic!

ROOMS = "light|fan|AC|television|home theatre|bedroom light|kitchen light|speaker|air conditioner|lamp".split("|")
ARTS = "Arijit Singh|Shreya Ghoshal|Jubin Nautiyal|A R Rahman|Kishore Kumar|Coldplay|Ed Sheeran|Atif Aslam|Lata Mangeshkar|Imagine Dragons".split("|")
NUMS = "ten|fifteen|twenty|twenty two|twenty four|thirty|forty|fifty|five|seven".split("|")
TPL = [
    "turn on the {r}", "turn off the {r}", "switch the {r} on", "switch the {r} off please",
    "make the {r} brighter", "set it to {n}", "volume {n}", "set the volume to {n} percent",
    "play something by {a}", "play a song by {a}", "I want to hear {a}",
    "can you turn off the {r}", "please switch on the {r}", "remind me in {n} minutes",
    "what is the temperature now", "how is the weather in Pune", "read me the news",
    "stop it", "stop the music", "next one", "go back", "louder", "a bit quieter",
    "good night", "good morning", "how are you", "thank you", "tell me something interesting",
    "it is so hot", "I am cold", "I am bored", "open Chrome on the Mac", "close that window",
    "dim the lights", "play the same song again", "start the timer", "cancel the timer",
    "change the song", "band karo", "gaana bajao", "light band karo", "ac band karo",
    "awaaz thodi kam karo", "agla gaana lagao", "gaana band karo", "awaaz kam karo", "thoda aur kam karo",
    "make it a little louder", "turn off the home theatre", "play the next song", "set the volume to thirty percent",
]
TALK = [l.strip().rstrip(".?!, ") for l in open(os.path.join(EARS, "talk.txt")) if 3 <= len(l.split()) <= 10]
CMDS = list(W.COMMANDS)
CLOSE = list(W.CLOSE)
PH, WT = list(W.LEXA), list(W.LEXA.values())

def en_sent(rng):
    for _ in range(20):
        u = rng.random()
        if u < 0.6:
            s = rng.choice(TPL).format(r=rng.choice(ROOMS), n=rng.choice(NUMS), a=rng.choice(ARTS))
        elif u < 0.8:
            s = rng.choice(CMDS)
        else:
            s = rng.choice(TALK)
        if s.lower().strip() not in KEPT:
            return s
    return "play some quiet songs"

def main():
    rng = random.Random(2027)
    np.random.seed(2027)
    # Build speaker-disjoint plan
    plan = {"pos": [], "neg": []}
    for k, np_cnt, nn_cnt in (("r", 4, 2), ("v", 12, 5), ("l", 90, 40), ("a", 40, 18)):
        cfg_path = V_MAP[k] + ".json"
        if not os.path.exists(cfg_path):
            print(f"Missing {cfg_path}, skipping {k}", flush=True)
            continue
        n_spk = json.load(open(cfg_path)).get("num_speakers", 1)
        kept_spk = [s for s in range(n_spk) if (k, s) not in TEST_SPK]
        print(f"Voice {k}: {len(kept_spk)}/{n_spk} train speakers (strictly disjoint from test)", flush=True)
        for s in kept_spk:
            plan["pos"].extend([(k, s)] * np_cnt)
            plan["neg"].extend([(k, s)] * nn_cnt)

    # Cap total so generation finishes fast on Mac while keeping strong Indian/US/UK diversity
    for kind, cap in (("pos", 2000), ("neg", 1000)):
        rng.shuffle(plan[kind])
        plan[kind] = sorted(plan[kind][:cap], key=lambda p: p[0])

    opts = ort.SessionOptions()
    opts.intra_op_num_threads = 2
    opts.inter_op_num_threads = 1
    t0 = time.time()

    for kind in ("pos", "neg"):
        cur = None
        clips, info = [], []
        for idx, (k, s) in enumerate(plan[kind]):
            if k != cur:
                voice = PiperVoice.load(V_MAP[k])
                voice.session = ort.InferenceSession(V_MAP[k], opts, providers=["CPUExecutionProvider"])
                cur = k
                sr = voice.config.sample_rate
                multi = voice.config.num_speakers > 1
            cfg = SynthesisConfig(
                speaker_id=s if multi else None,
                length_scale=rng.uniform(0.75, 1.45),
                noise_scale=rng.uniform(0.35, 0.90),
                noise_w_scale=rng.uniform(0.40, 1.00),
                normalize_audio=True,
            )
            text = en_sent(rng)
            comma = "," if rng.random() < 0.25 else ""
            try:
                if kind == "neg":
                    w = rng.choice(["", rng.choice(CLOSE), rng.choice(CLOSE)])
                    full = f"{text}{comma if w else ''} {w}".strip() + "."
                    x = np.concatenate([a.audio_float_array for a in voice.synthesize(full, cfg)])
                    what = full
                else:
                    u = rng.random()
                    if u < 0.30:
                        # Text mode with glued or normal
                        nm = rng.choice(["Lexa", "Leksa", "Alexa"])
                        if rng.random() < 0.55:
                            full = f"{text}{nm}."
                        else:
                            full = f"{text}{comma} {nm}{rng.choice(['.', '.', '!', '?'])}"
                        x = np.concatenate([a.audio_float_array for a in voice.synthesize(full, cfg)])
                        what = full
                    else:
                        # Phoneme mode: glued (no space) 40% of the time, often unstressed at sentence end
                        q = [p for g in voice.phonemize(text) for p in g]
                        while q and q[-1] in ".?!,;: ":
                            q.pop()
                        nm = rng.choices(PH, WT)[0].rstrip(".?!")
                        ru = rng.random()
                        if ru < 0.35:
                            nm = nm.replace("ˈ", "")
                        elif ru < 0.60:
                            nm = nm.replace("ˈ", "ˌ")
                        sep = [] if rng.random() < 0.45 else (list(comma) + [" "])
                        q += sep + list(nm) + [rng.choice("..?!")]
                        x = voice.phoneme_ids_to_audio(voice.phonemes_to_ids(q), cfg)
                        what = f"{text}{'' if not sep else ' '}{nm}"
                x = np.asarray(x[0] if isinstance(x, tuple) else x, np.float32)
            except Exception as e:
                continue
            if sr == 22050:
                x = resample_poly(x, 320, 441).astype(np.float32)
            mx = np.abs(x).max()
            if mx < 1e-4:
                continue
            e = np.abs(x) > 0.02 * mx
            i, j = int(np.argmax(e)), len(x) - int(np.argmax(e[::-1]))
            x = x[max(0, i - 160):j + 160]
            if len(x) < 6000:
                continue
            rms = float(np.sqrt(np.mean(x[np.abs(x) > 0.05 * np.abs(x).max()] ** 2)) + 1e-9)
            clips.append(np.clip(x / rms * 2000.0, -32767, 32767).astype(np.int16))
            info.append([f"{k}{s}", s, what])
            if (idx + 1) % 500 == 0:
                print(f"piper_{kind}: {idx+1}/{len(plan[kind])} ({len(clips)} ok), {time.time()-t0:.0f}s", flush=True)
        np.savez(os.path.join(OUT, f"piper_{kind}.npz"), x=np.concatenate(clips), n=np.array([len(c) for c in clips], np.int32))
        json.dump(info, open(os.path.join(OUT, f"piper_{kind}.json"), "w"), ensure_ascii=False)
        print(f"piper_{kind} DONE: {len(clips)} clips, {sum(len(c) for c in clips)/16000:.0f}s, {time.time()-t0:.0f}s", flush=True)

if __name__ == "__main__":
    main()
