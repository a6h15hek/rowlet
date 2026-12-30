# The name "Lexa"

[← back to the start](../README.md)

Rowlet has to know its name on the chip itself, all the time, without the internet. There was no ready-made network for "Lexa". So it got its own.

## Two networks

| | First network | Second network |
|---|---|---|
| Knows | the name **before** a wish: "Lexa, play some music" | the name as the **last** word: "play some music, Lexa" |
| File | [`lexa.tflite`](../firmware/models), 62 kB | [`lexa_last.tflite`](../firmware/models), 62 kB |
| Looks | 100 times a second | the same, but it only counts if it is quiet for 0.52 s afterwards |

Both are small networks of the kind that [microWakeWord](https://github.com/kahrendt/microWakeWord) makes. Together with cleaning the sound they need 1.6 ms of every 10 ms.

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

**The name last, computer voices,** second network, out of 100:

| | Quiet room | Fan on | Music plays |
|---|---|---|---|
| right behind the sentence | 81 | 71 | 54 |
| after a comma | 87 | 72 | 59 |
| for comparison: the first network, right behind | 9 | 5 | 6 |

With both networks together, after a short pause: about 90 of 100.

**The name last without a pause, a real voice,** 25 recorded sentences that no network was trained with:

| | the ear hears the name | Rowlet starts to listen |
|---|---|---|
| on the device, at first | 0 | 0 |
| on the device, now | 14 | 8 |
| on a computer, the network of today | 19 | 10 |
| on a computer, the next network | 23 | being tested |

- **Why nothing at first?** [The second network was never switched on](14-lessons.md#an-ear-that-was-never-switched-on).
- **What makes it hard?** The word before runs straight into the name, and at the end of a sentence people say it shorter and softer. With a gap of only 0.15 s almost all are found.
- **Why does it not start every time it hears the name?** It waits until it is quiet for half a second, so that a word in the middle of a sentence does not count. A fan or people in the room make that hard. This rule gets better next.

The device was tested without a sound: [a small script](../tools/lexa/count.sh) sends the recordings straight into its ears, and it only writes down what it would do. Four sentences without the name: no wrong start.

## Wrong alarms

| While | First network | Second network |
|---|---|---|
| people talk without a break | 4 an hour | 0.7 an hour |
| music plays without a break | 5.3 an hour | 0.7 an hour |

A wrong alarm costs nothing: the model hears that nobody said the name, and Rowlet stays silent. While its own Mac plays music, the second network is off, and the words of a song never count as a wish.

## What goes along with the name

Rowlet keeps the last seconds of sound in its own memory, and overwrites them all the time. Only when the name is heard, up to about 20 words from before it go along, if there was no longer pause in between. So *"it is so hot in here, Lexa"* and *"I need some light music. Lexa, play it"* both work.
