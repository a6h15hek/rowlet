"""Makes the sounds for the bench: something that has the loudness and the rhythm of a spoken sentence, a whistle, and a voice for the answers. No recording of anybody."""
import numpy as np, os
os.makedirs('sounds', exist_ok=True); rng = np.random.default_rng(5)
def vowel(sec, rate, f0, formants, top=60):
    t = np.arange(int(sec * rate)) / rate; pitch = f0 * (1 + .04 * np.sin(2 * np.pi * 3 * t)); ph = 2 * np.pi * np.cumsum(pitch) / rate; x = np.zeros_like(t)
    for k in range(1, top):
        f = f0 * k
        if f > rate / 2 - 300: break
        x += sum(a * np.exp(-((f - c) / w) ** 2) for c, w, a in formants) * np.sin(k * ph + k)
    return x * np.minimum(1, np.minimum(t / .03, (t[-1] - t) / .05).clip(0))
A = [(730, 120, 1), (1100, 150, .6), (2500, 250, .2)]; E = [(530, 100, 1), (1850, 180, .5), (2500, 250, .3)]; O = [(570, 100, 1), (850, 120, .7), (2400, 250, .1)]
def sentence(rate, f0, words):                                     # words: (seconds, sound, pause after it)
    out = [np.zeros(int(.12 * rate))]
    for s, v, p in words: out += [vowel(s, rate, f0, v), np.zeros(int(p * rate))]
    x = np.concatenate(out); return x / np.abs(x).max()
def save(name, x, level): (x * level * 32767).astype('<i2').tofile('sounds/' + name)
save('voice.pcm', sentence(16000, 130, [(.22, E, .03), (.24, A, .16), (.2, O, .05), (.3, A, .06), (.18, E, .05), (.35, O, .05), (.3, A, .1)]), .25)      # "Lexa, ..."
t = np.arange(int(.45 * 16000)) / 16000; save('whistle.pcm', np.sin(2 * np.pi * (1500 * t + 500 * t * t)) * np.minimum(1, np.minimum(t / .02, (t[-1] - t) / .02)), .3)
save('answer.pcm', np.tile(sentence(24000, 220, [(.2, A, .05), (.25, E, .04), (.18, O, .06), (.3, A, .12)]), 30), .3)                          # 24 000 a second, like Google's
save('bang.pcm', np.concatenate([rng.normal(0, 1, 800) * np.exp(-np.arange(800) / 150), np.zeros(800)]).clip(-3, 3) / 3, .8)
print('sounds are ready')
