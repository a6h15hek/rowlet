# Rowlet's own program

For the ESP32-S3 with 16 MB flash and 8 MB extra memory (N16R8), with [ESPHome](https://esphome.io) 2026.12.2 or later.

**Build and load it:** [the guide](../docs/04-program.md) · **How it works:** [from your voice to the answer](../docs/01-how-it-works.md)

| File | What it does |
|---|---|
| `rowlet.yaml` | pins, Wi-Fi, your town, how Rowlet calls you |
| `components/rowlet/body.cpp` | hearing, face, light, remotes, web pages |
| `components/rowlet/brain.cpp` | the talk with Gemini and every action |
| `components/rowlet/mind.h` | what the model is told, what it may do, which models are used |
| `components/rowlet/memory.h` | the last hour |
| `components/rowlet/timers.h`, `home.h` | many timers, and what is on |
| `components/rowlet/face.h`, `play.h`, `canvas.h`, `fonts.h` | the eyes, the games, the display |
| `components/rowlet/feel.h` | music and its beat, talking, laughing, quiet |
| `components/rowlet/ears.h`, `whistle.h`, `tone.h`, `sound.h`, `echo_speex.c` | when a sentence is over, whistles and beeps, the speaker, its own voice out of the microphone |
| `components/rowlet/mac.h`, `mac.cpp` | the way to the Mac app |
| `components/rowlet/phone.h`, `phone.cpp`, `sign.h` | the way to the phone, at home and over the internet, with signatures |
| `components/rowlet/lg.h` | the language of an LG air conditioner |
| `components/rowlet/line.h`, `json.h` | the internet, small tools |
| `components/rowlet/__init__.py`, `microphone.py` | tells ESPHome about it, and sets the network values that a smooth voice needs |
| `models/` | the two networks that know the name ([how they were made](../tools/lexa)) |
| `fonts/make_fonts.py` | made `fonts.h` |

**Other people's work in here:** the echo remover is from [Speex](https://www.speex.org) (BSD licence, at the top of `echo_speex.c`). The letters are from the font Nunito (SIL Open Font License, [`fonts/OFL-Nunito.txt`](fonts/OFL-Nunito.txt)). ESPHome loads the rest while building.
