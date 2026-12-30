# What I learned

[← back to the start](../README.md)

Things that cost hours, so that they cost you minutes.

## The voice broke all the time, and it was not the Wi-Fi

The signal was excellent, and still there were gaps. The mailbox for incoming packets on the chip had room for 6, but Google may send 14 at once. The rest was thrown away and sent again. **With a bigger mailbox: 800 kB a second instead of 120.** The settings are in [`__init__.py`](../firmware/components/rowlet/__init__.py).

## Exact numbers are slow

Taking its own voice out of the microphone needed 8.9 of every 10 ms. The chip has no hardware for very exact numbers (`double`). With normal ones (`float`) and the fast memory: 2.3 ms.

## It listened to itself

In talk mode it heard its own voice, took it for a person, and stopped after half a second. Two things helped: more room for loud sounds in the microphone while it speaks, and a rule that knows how loud its own voice may still be. In a test with 140 answers: none stopped by itself.

## A root of a negative number

One picture asked for it. The result is "not a number", the loop that used it never ended, and Rowlet hung as soon as music played. Now the tests run with checks for exactly this, and after three crashes it goes on with a simple face.

## A long memory makes a model slower and more wrong

One endless talk got bigger with every sentence, and old mistakes were repeated. **A new talk each time with a good short summary is better in every way.** [The numbers](07-memory-and-timers.md#why-every-talk-is-a-new-one)

## Tell a model what "it" means before it has to guess

Rowlet works out itself which device "louder" would mean now, and writes it into the text. This one line did more than long explanations.

## Never believe "done"

A model says "done" even if it forgot to do it. So the program checks if an action was really called.

## The remote with only one power button

"On" and "off" are the same button. If you press it blindly, you switch the wrong way half of the time. The answer was not a cleverer signal, but honesty: know how sure you are, and ask if you are not.

## Freezing YouTube

After Chrome was closed, YouTube stood still for minutes. The reason was in the browser tool, in every version since 0.0.84. The version before it works, 16 of 16 times. ([The report](https://github.com/microsoft/playwright/issues/44915))

## Computer voices are not people

The network for the name at the end of a sentence found 81 of 100 computer voices, and 19 of 25 sentences of a real one. On the device, in a real room, only 14. Real people glue the name to the word before and say it softer. **Test early with real recordings, even if there are only 30.**

## An ear that was never switched on

On a computer the second network found 19 of 25 real sentences, on the device none. So the search went through the sound, the training and all the rules. The reason was none of them: ESPHome switches on only the first wake word by itself, and every other one waits until somebody enables it. One line in [`rowlet.yaml`](../firmware/rowlet.yaml) does it. **Before you make something better, look if it runs at all.** Now the device says itself how many of its two ears listen.

## Every long vowel was a beep

Rowlet listens for the beep of the AC to know if a command arrived. Right after its own signal that works very well. But the same check ran all day, and there it took long vowels for beeps: about 110 times in one hour of talk. Each time it was not sure any more if the AC is on. Now it learns the tone and the loudness of this one AC from its own commands. In 90 minutes of talk and noise: no wrong one. **What is good right after a signal is not good all day.**

## The timer that paused the music

"Set a timer for one minute." After one minute there was no bell, and the music stopped. The model had called it a timer *for a device*, but had named no device. The program looked for the device, found none, and took the last thing on its list: the Mac. **Do not let a model choose a label that the program can work out itself.** Now only two things count: is there a device, and is there something to do? If not, it is a timer, and it rings.

## Two assistants are better than one

Limits run out at the worst moment. Claude and Gemini on the Mac, three voice models in Rowlet: each one takes over when another is used up, and you notice nothing.

## Test without the device

The real program runs on a computer, with a pretend Google and a pretend AC. A mistake shows up in a minute instead of in the room at night.

## The update that would have stopped the chip

Updates over the internet passed every test on the computer. On the chip they would have stopped it in the middle: the part that talks with the phone has its working memory in the big, slow memory chip, and that memory cannot be reached while the flash is written. Now a small helper with its own fast memory does the writing. **A test on a computer does not know the limits of the chip.**

## Healthy, but nobody talked

A new program must show within three minutes that it works, also that it reaches Google. But Rowlet opened that line only after the first talk. A good update at night would have been taken back, because nobody said a word. Now a new program tries the line by itself.
