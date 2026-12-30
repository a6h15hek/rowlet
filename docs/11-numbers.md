# All numbers

[← back to the start](../README.md)

Measured in December 2026 on the finished device, if nothing else is said. **What did not go well stands here too.**

<img src="../images/score.png" width="100%" alt="Share of tries that were right">

## Hearing

| Test | How | Result |
|---|---|---|
| "Lexa" first, a real voice | from 1 m, the usual place, the far corner, softly, with the fan on | **61 of 61** |
| Time until it knows | after the end of the word | 0.05 s |
| "Lexa" last, after a short pause | computer voices with the noise of the room | about 90 % |
| "Lexa" last, no pause, a real voice | 25 recordings played into the device: quiet room, fan, loud music | **20 of 25**: 15 of 15, 5 of 5, 0 of 5. At first it was [0 of 25](14-lessons.md#an-ear-that-was-never-switched-on) |
| "Lexa" last, no pause | computer voices, on a computer with a softer limit: quiet, fan, music | 91, 76, 75 of 100 |
| Wrong alarms, people talk without a break | first network, second network | 4 and about 5 an hour. It stays silent then |
| Whole sentences, word by word | next to a loud ceiling fan | 6 of 8 |
| The ready-made name "Hey Jarvis", which came first | as delivered, then adjusted | 7 of 22, then 21 of 22 |

## The room it stands in

| | |
|---|---|
| Quiet at night | 48 dB |
| Ceiling fan on | 69 to 71 dB |
| A voice from 1 m, from the far corner, soft | 91, 86, 84 dB |
| A sound dies away in | 0.4 s |

*These are the decibels of Rowlet's own microphones. A sound meter shows less.*

## Understanding

Eight situations, for example "music plays on the soundbar". Then a short sentence like "louder" or "switch it off". It counts as right if the right action goes to the right device.

| Model | Right |
|---|---|
| gemini-3.8-live | 37 of 37 |
| gemini-4-live | 40 of 41. The wrong one: a computer voice read the Hindi word for "sound" badly |

## Speed

| | |
|---|---|
| Your sentence is over | noticed after 0.6 to 1.2 s |
| First sound of the answer | 1.08 s after the sentence went out. A typed question: 0.64 s |
| Short command, from your last word to the answer | about 1.5 to 2 s |
| With a task for the Mac | 1.7 to 2.0 s |
| The AC beeps | 0.136 to 0.144 s after the infrared signal |
| Pause, go on, on the Mac | 0.003 to 0.009 s, 0.008 to 0.011 s |
| A song by its name | 1.0 to 4.4 s |
| Phone at home: state | 0.055 s |
| Phone away: command and answer | 0.299 s |
| Phone app starts | 0.12 s |

## The chip

| | |
|---|---|
| Program | 1.66 MB of 16 MB |
| Work for the sound | 1.9 ms of every 10 ms |
| Fast memory that stays free | about 100 kB |
| Wi-Fi in its place | −34 to −46 dBm |
| Packets between Mac and Rowlet | 100 of 100 arrived, 11 ms |

## Doing it

| Test | Result |
|---|---|
| 20 wishes on the real YouTube | 20 of 20, one tab |
| Music wishes sorted right | 82 of 82 |
| Chrome killed, then music | 16 of 16 |
| Timers: situations from real life | 64 of 64 |
| Timers: 100,000 made-up days | 226,373 came to their end, none twice, none lost |
| Widgets: buttons | 12 of 12 |
| Over the internet, with strangers | 9 of 9 |

## Try the tests yourself

| Where | What |
|---|---|
| [`tools/bench`](../tools/bench) | the real program with a pretend Google, in 14 scenes. It is built with all checks for memory mistakes |
| [`tools/timers-test`](../tools/timers-test) | timers and what is on |
| [`tools/cloud`](../tools/cloud) | updates: signature, 1,000 stops at random places, the way back |
| `mac-app/test/cases.mjs`, `music-wishes.mjs` | the Mac app |
| `android-app/bridge/test-*.mjs`, `firebase/test-rules.mjs` | signatures, strangers, cut lines |
