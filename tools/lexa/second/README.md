# The new second network

These scripts made today's [`lexa_last.tflite`](../../../firmware/models), 30 December 2026: 93 kB, 49,825 numbers. It knows "Lexa" as the last word of a sentence, right behind the word before. Google's Antigravity wrote them, and they are here exactly as they were used, so you have to adapt the paths.

| Step | Script | What it does |
|---|---|---|
| 1 | `gen_piper.py`, `gen_macos.py` | computer voices say sentences with "Lexa" glued to the end, and thousands without it. Piper voices and the Indian voices of macOS |
| 2 | `build_feats.py` | puts every sentence into a real situation: echo of the room, a fan, real music, the name 0 to 20 dB softer than the sentence |
| 3 | `train_ear.py` with `net_big96.json` | trains. Three rounds, each one with the mistakes of the round before |

It needs TensorFlow, microWakeWord in a folder `mww`, `pymicro-features`, and the free collections LibriSpeech (people who read) and GTZAN (music). On a MacBook Air one round takes about 15 minutes and makes the computer slow.

**What is not here:** the recordings. The 25 sentences of [the test](../../../docs/05-the-name.md#success-rate) were never used for this network.
