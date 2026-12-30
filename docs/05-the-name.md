# The name "Lexa"

[← back to the start](../README.md)

Rowlet has to know its name on the chip itself, all the time, without the internet. There was no ready-made network for "Lexa". So it got its own.

## Two networks

| | First network | Second network |
|---|---|---|
| Knows | the name **before** a wish: "Lexa, play some music" | the name as the **last** word: "play some music, Lexa" |
| File | [`lexa.tflite`](../firmware/models), 62 kB | [`lexa_last.tflite`](../firmware/models), 93 kB |
| Looks | 100 times a second | the same, but it only counts if it gets quiet afterwards, or much softer than the name was, for half a second |

Both are small networks of the kind that [microWakeWord](https://github.com/kahrendt/microWakeWord) makes. Together with cleaning the sound they need 1.9 ms of every 10 ms.

A whistle and the button work too, for when it is too loud to talk.

## How they were trained

| Step | What |
|---|---|
| 1 | computer voices say "Lexa" in 31 ways, from "Leksa" to "Lexaa", and thousands of other words and sentences, many of them close to it: Lexus, election, relax |
| 2 | every word is put into a real situation: the echo of 600 made-up rooms, the sound of Rowlet's case, a fan, talk before and after |
| 3 | the network is trained, then it listens to hours of talk. Every place where it rings by mistake goes into the next round |
| 4 | the test: whole recordings one after the other, exactly as the chip hears them |

The scripts are in [`tools/lexa`](../tools/lexa). With them you can make a network for another name.

## Success rate

**The name first, a real voice:** 61 of 61, from 1 metre to the far corner, softly, and next to a loud fan.

**The name last without a pause, a real voice.** 25 recorded sentences, and no network was trained with them. They were played into the real device without a sound: [a small script](../tools/lexa/count.sh) sends the recordings straight into its ears, and the device only writes down what it would do.

| On the device | hears the name | starts to listen | quiet room | fan on | loud music |
|---|---|---|---|---|---|
| at first | 0 | **0** | 0 of 15 | 0 of 5 | 0 of 5 |
| second network [switched on](14-lessons.md#an-ear-that-was-never-switched-on) | 14 | **8** | 6 of 15 | 2 of 5 | 0 of 5 |
| new second network | 23 | **20** | 15 of 15 | 5 of 5 | 0 of 5 |

Four sentences without the name: never a wrong start.

- **What makes it hard?** The word before runs straight into the name, and at the end of a sentence people say it shorter and softer. With a gap of only 0.15 s even the first try found almost all.
- **What helped?** Training with names that are glued to the word before and 0 to 20 dB softer than the sentence, with a fan and with real music behind them. The network is also half as big again: 93 kB instead of 62.
- **Why not with loud music?** After the name it has to be quiet for half a second, or at least much softer than the name was, so that a word in the middle of a sentence does not count. Loud music never gets that soft. When the music comes from its own Mac, Rowlet knows it, and checks such a sentence silently. That is new and not counted yet.

**The name last, computer voices,** new second network, out of 100. Measured on a computer with a limit of 0.75. The device is stricter (0.93), so that it rings less by mistake:

| | Quiet room | Fan on | Music plays |
|---|---|---|---|
| right behind the sentence | 91 | 76 | 75 |
| after a comma | 91 | 85 | 70 |
| for comparison: the first network, right behind | 9 | 5 | 6 |

## Wrong alarms

| While | First network | Second network |
|---|---|---|
| people talk without a break | 4 an hour | about 5 an hour |

A wrong alarm costs nothing: the model hears that nobody said the name, and Rowlet stays silent. While its own Mac plays music, a hit of the second network is only checked silently: no face, no sound, the music stays loud, and Rowlet acts only if the name is really in the words. At most 20 times in an hour. So the words of a song never count as a wish.

## What goes along with the name

Rowlet keeps the last seconds of sound in its own memory, and overwrites them all the time. Only when the name is heard, up to about 20 words from before it go along, if there was no longer pause in between. So *"it is so hot in here, Lexa"* and *"I need some light music. Lexa, play it"* both work.
