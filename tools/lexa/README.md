# How "Lexa" was made

There was no ready-made network for the name "Lexa". These are the scripts that made [`firmware/models/lexa.tflite`](../../firmware/models), 29 December 2026. **You do not need them to build Rowlet.** They show how it was done, if you want another name.

The network is a small one from [microWakeWord](https://github.com/kahrendt/microWakeWord), the project that ESPHome uses.

| Step | Script | What it does |
|---|---|---|
| 1 | `words.py`, `tts.py` | computer voices ([Piper](https://github.com/OHF-Voice/piper1-gpl)) say "Lexa" in 31 ways, and thousands of other words and sentences in English and Hindi, many of them close to "Lexa": Lexus, election, relax, लेकिन |
| 2 | `bank.py` | collects free recordings: 58 people who talk, and everyday noises |
| 3 | `rir.py` | makes the echo of 600 small rooms |
| 4 | `aug.py` | puts every word into a real situation: echo, the colour of Rowlet's case, fan, talk before and after |
| 5 | `train.py` | trains the network |
| 6 | `hard.py` | finds the places where it still rings by mistake. They go into the next round of step 5 |
| 7 | `convert.py` | makes the small file for the chip |
| 8 | `stream.py`, `real.py`, `check_stream.py` | the test: whole recordings, one after the other, exactly as the chip hears them |
| 9 | `count.sh` | the test on the real device: your recordings go straight into its ears, without a sound, and it only writes down when it hears its name |

**The second network, for the name as the last word** (`lexa_last.tflite`), was made the same way at first, with the name at the end of whole sentences: `last.py`. Today's one is better and has its own scripts: [`second/`](second).

Three rounds of training. Result with a real voice, from 1 metre to the far corner, softly and with the fan on: **61 of 61 heard**, about 0.05 seconds after the word. While people talk all the time it rings by mistake 3 to 4 times an hour. Then Google hears that nobody said the name, and Rowlet stays silent.

**What is not here:** the recordings. They are somebody's voice. Record your own: 5 calls each from near, far, softly and with a fan on, 16 bit, 16 kHz, one channel.

You also need TensorFlow, microWakeWord in a folder `mww`, and `mf.so`: the part of [esp-micro-speech-features](https://github.com/esphome/esp-micro-speech-features) that turns sound into a picture, compiled for your computer.
