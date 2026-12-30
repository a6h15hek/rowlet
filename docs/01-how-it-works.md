# How it works: from your voice to the answer

[← back to the start](../README.md)

<img src="../images/talk.gif" width="100%" alt="One command, second by second">

## One command, step by step

| Time | What happens | File in [`firmware/components/rowlet`](../firmware/components/rowlet) |
|---|---|---|
| always | the microphone is cleaned from hum and from Rowlet's own voice, 100 times a second | `ears.h`, `echo_speex.c` |
| 0 s | you say "Lexa". A small network on the chip knows it about 0.05 s after its end | [`models/`](../firmware/models) |
| 0 s | the line to Google is open already, with [everything that is true now](07-memory-and-timers.md) | `line.h`, `brain.cpp` |
| while you speak | your voice goes out in pieces of 40 ms. The seconds before the name go along, so that nothing is lost | `brain.cpp` |
| + 0.6 to 1.2 s | silence: your sentence is over. An unfinished one gets more time | `ears.h` |
| + 0.3 to 1.3 s | Gemini calls an action, or the answer starts | `brain.cpp`, `mind.h` |
| then | the voice comes faster than it is spoken. Rowlet keeps it and plays it evenly | `sound.h` |

So a short command is answered about 1.5 to 2 seconds after your last word.

## The voice itself goes to the model

There is no "speech to text" step in between. The model hears the sound, so it also hears how something is said, and it can deal with *"um"*, a change of mind (*"AC to 22, no, 24"*) and two languages in one sentence. It answers with a voice, and with **actions** like `set_ac`, `press_button` or `ask_mac`.

## Who talks to whom

<img src="../images/system.gif" width="100%" alt="Rowlet, Gemini, the devices, the Mac, the phone, and what goes between them">

| Way | What goes over it |
|---|---|
| Rowlet ↔ Gemini | one encrypted line (WebSocket). Your voice out, voice and actions back |
| Rowlet → AC, soundbar, TV, fan | infrared, by three LEDs in three directions |
| AC → Rowlet | its beep. Rowlet listens for exactly this tone |
| Rowlet ↔ Mac | home Wi-Fi. Every message carries a signature |
| Phone ↔ Rowlet | at home directly, away from home through a Firebase database. Signed too |

**Rowlet works alone.** The Mac and the phone can be off. Then it says so if you ask for music, and everything else goes on.

## The model decides, the program has the last word

A model can be wrong. So Rowlet checks what it wants to do. Each of these rules came out of a real mistake:

| What went wrong once | What the program does now |
|---|---|
| "Switch on the soundbar" went to the Mac, which has no infrared | a wish for a remote control never gets through to the Mac |
| "Volume to 30" became one small step down | a number that was said counts exactly |
| "Louder" went to the wrong device | it goes to the one that makes the sound |
| "Done", but nothing had happened | if an answer claims something and no action was called, the model is asked once more, without a sound |
| the power button of the soundbar only toggles | if Rowlet is not sure whether it is on, it asks instead of guessing |

## Three models, and it changes by itself

Google's free key has limits for each model. Rowlet knows them and takes the next one when one is used up, without a word:

| Model | First sound after your sentence |
|---|---|
| gemini-4-live | 0.3 to 0.5 s |
| gemini-3.8-live | 0.8 to 1.2 s |
| gemini-3.1-flash-live-preview | 0.7 to 1.1 s |

For a hard question it asks a bigger text model first and then speaks the answer. The name of the model that answers stands very small on the display.

## Two halves of the chip

| Processor 0 | Processor 1 |
|---|---|
| Wi-Fi, the talk with Google, the web pages | microphones, the name, the echo, the speaker, the face |

Both are watched. If one hangs for 15 seconds, Rowlet starts again and writes down what happened before.

**What it needs:** 1.66 MB of program, and 1.6 ms of every 10 ms for the sound. About 100 kB of the fast memory stay free.
