"""Synthesize end-of-sentence & glued 'Lexa' positives and close negatives using macOS Indian voices.
Uses `say -o` (writes to file, NEVER plays audio). Strictly excludes test sentences from ears/sentences.json.
"""
import json, os, random, subprocess, tempfile, time
from concurrent.futures import ThreadPoolExecutor
import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EARS = os.path.join(ROOT, "ears")
OUT = os.path.join(ROOT, "tools", "synth")
os.makedirs(OUT, exist_ok=True)

S = json.load(open(os.path.join(EARS, "sentences.json")))
KEPT = {s.lower().strip() for s in S["tail_en"] + S["tail_hi"] + S["talk"]}

EN_VOICES = ["Aman", "Rishi", "Tara"]
HI_VOICES = ["Lekha"]

PREFIX_EN = [
    "turn on the light", "switch off the fan", "play some music", "stop the music",
    "band karo", "gaana bajao", "light band karo", "ac chalu karo", "volume kam karo",
    "ac band karo", "awaaz thodi kam karo", "agla gaana lagao", "gaana band karo", "awaaz kam karo",
    "make it louder", "a bit quieter", "pause it", "next song", "set a timer",
    "good morning", "good night", "thank you", "what time is it", "how is the weather",
    "open Chrome", "close that", "tell me a joke", "remind me later", "cancel that",
    "it is too hot", "I am feeling cold", "switch off the TV", "turn up the volume",
    "connect to the speaker", "play something nice", "play Arijit Singh", "play Coldplay",
    "set it to twenty four", "make it cooler", "dim the lights", "check the news",
    "I want to sleep", "wake me up at seven", "start the timer", "read the news",
    "who won the match", "is it raining", "repeat that", "go back", "skip this song",
    "mute the sound", "unmute it", "lower the volume", "increase the loudness",
]
GLUED_TAIL = ["music", "band", "light", "fan", "timer", "song", "ac", "tv", "stop", "off", "on", "karo", "bajao", "chalao", "lagao", "sunao", "batao", "do", "louder", "quieter", "now", "please", "bro", "yaar", "loud", "quiet", "next", "pause", "play", "home", "heat", "cool", "time", "news", "joke", "it"]
NAME_EN = ["Lexa", "Leksa", "Alexa", "Leksha", "Lexa!", "Lexa?"]
NAME_HI = ["लेक्सा", "लैक्सा", "अलेक्सा", "लेक्षा", "लेकसा"]
HI_SENT = [
    "गाना बदलो", "लाइट बंद करो", "पंखा चालू करो", "आवाज़ बढ़ाओ", "म्यूज़िक बंद करो",
    "मुझे एक जोक सुनाओ", "आज का दिन कैसा है", "ठंड लग रही है", "बहुत गर्मी है",
    "टीवी चालू करो", "रोमांटिक गाने लगाओ", "टाइमर बंद करो", "फिर से बजाओ",
    "थोड़ा और", "रुक जाओ", "मुझे नींद आ रही है", "समाचार सुनाओ", "आवाज़ कम करो",
    "लाइट जला दो", "पंखा बंद कर दो", "एसी चालू कर दो", "गाना रोक दो", "दूसरा गाना लगाओ",
]
CLOSE_EN = [
    "Lexus", "lecture", "electric", "election", "relax", "relaxing", "Alex", "Alexander",
    "flexible", "complex", "legs", "eggs", "next", "next one", "text", "Texas", "taxi",
    "Mexico", "luxury", "Lakshmi", "let's see", "let's go", "less so", "lesson", "letter",
    "level", "lemon", "nexus", "exit", "extra", "excellent", "exactly", "actually",
    "access", "elastic", "plastic", "selection", "collection", "respect", "expect it",
    "perfect", "looks at", "like so", "locks", "laptop", "legacy", "legal", "excuse me",
    "extension", "latest", "left side", "eleven", "elephant", "echo", "Siri", "Google",
    "okay", "taxes", "boxes", "maximum", "Alaska", "relatives", "reflects", "connects",
]

def synth_one(args):
    voice, text, rate, out_path = args
    try:
        cmd = ["say", "-v", voice, "-r", str(rate), "-o", out_path, "--data-format=LEI16@16000", text]
        r = subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15)
        if r.returncode != 0 or not os.path.exists(out_path):
            return None
        x, sr = sf.read(out_path, dtype="int16")
        if x.ndim > 1:
            x = x[:, 0]
        if sr != 16000:
            from math import gcd
            g = gcd(16000, sr)
            x = np.clip(resample_poly(x.astype(np.float32), 16000 // g, sr // g), -32767, 32767).astype(np.int16)
        xf = x.astype(np.float32)
        m = np.abs(xf).max()
        if m < 50:
            return None
        e = np.abs(xf) > 0.02 * m
        i, j = int(np.argmax(e)), len(xf) - int(np.argmax(e[::-1]))
        xf = xf[max(0, i - 160):j + 160]
        if len(xf) < 4000:
            return None
        rms = float(np.sqrt(np.mean(xf[np.abs(xf) > 0.05 * np.abs(xf).max()] ** 2)) + 1e-9)
        return np.clip(xf / rms * 2000.0, -32767, 32767).astype(np.int16)
    except Exception:
        return None
    finally:
        if os.path.exists(out_path):
            try: os.remove(out_path)
            except OSError: pass

def main():
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=["all", "pos", "neg"], default="all")
    args = ap.parse_args()
    rng = random.Random(2026)
    t0 = time.time()
    tmp = tempfile.mkdtemp(prefix="rowlet_say_")
    pos_tasks, neg_tasks = [], []
    # Check available voices
    out_v = subprocess.check_output(["say", "-v", "?"], text=True)
    avail = {line.split()[0] for line in out_v.splitlines() if line.strip()}
    en_v = [v for v in EN_VOICES if v in avail]
    hi_v = [v for v in HI_VOICES if v in avail]
    print(f"Using macOS voices: EN={en_v}, HI={hi_v}", flush=True)

    # Positives: ~720 EN + ~180 HI = ~900 clips (fast & clean, no sound played!)
    idx = 0
    for v in en_v:
        for _ in range(240):
            u = rng.random()
            nm = rng.choice(NAME_EN)
            rate = rng.randint(145, 235)
            if u < 0.35:
                # Glued right behind the last word with no space!
                w = rng.choice(GLUED_TAIL)
                p = rng.choice(PREFIX_EN)
                txt = f"{p} {w}{nm}" if rng.random() < 0.7 else f"{w}{nm}"
            elif u < 0.80:
                p = rng.choice(PREFIX_EN)
                sep = ", " if rng.random() < 0.25 else " "
                txt = f"{p}{sep}{nm}"
            else:
                txt = f"{nm}"
            if txt.lower().strip() in KEPT:
                continue
            pos_tasks.append((v, txt, rate, os.path.join(tmp, f"p{idx}.wav")))
            idx += 1
    for v in hi_v:
        for _ in range(180):
            nm = rng.choice(NAME_HI)
            rate = rng.randint(145, 225)
            u = rng.random()
            if u < 0.75:
                p = rng.choice(HI_SENT)
                sep = ", " if rng.random() < 0.2 else " "
                txt = f"{p}{sep}{nm}"
            elif u < 0.90:
                txt = f"{rng.choice(HI_SENT)}{nm}"
            else:
                txt = nm
            pos_tasks.append((v, txt, rate, os.path.join(tmp, f"p{idx}.wav")))
            idx += 1

    # Close negatives: ~450 EN + ~90 HI
    for v in en_v:
        for _ in range(150):
            rate = rng.randint(145, 235)
            p = rng.choice(PREFIX_EN)
            w = rng.choice(CLOSE_EN)
            txt = f"{p} {w}" if rng.random() < 0.7 else f"{w}"
            neg_tasks.append((v, txt, rate, os.path.join(tmp, f"n{idx}.wav")))
            idx += 1
    for v in hi_v:
        for _ in range(90):
            rate = rng.randint(145, 225)
            txt = rng.choice(HI_SENT)
            neg_tasks.append((v, txt, rate, os.path.join(tmp, f"n{idx}.wav")))
            idx += 1

    for kind, tasks in (("pos", pos_tasks), ("neg", neg_tasks)):
        if args.only != "all" and kind != args.only:
            continue
        clips, info = [], []
        with ThreadPoolExecutor(max_workers=3) as ex:
            for (v, txt, rate, _), wav in zip(tasks, ex.map(synth_one, tasks)):
                if wav is not None:
                    clips.append(wav)
                    info.append([f"mac_{v}", 0, txt])
        np.savez(os.path.join(OUT, f"mac_{kind}.npz"), x=np.concatenate(clips), n=np.array([len(c) for c in clips], np.int32))
        json.dump(info, open(os.path.join(OUT, f"mac_{kind}.json"), "w"), ensure_ascii=False)
        print(f"mac_{kind}: {len(clips)} clips, {sum(len(c) for c in clips)/16000:.0f}s, {time.time()-t0:.1f}s", flush=True)
    try: os.rmdir(tmp)
    except OSError: pass

if __name__ == "__main__":
    main()
