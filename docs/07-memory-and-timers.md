# Memory, timers, and what is on

[← back to the start](../README.md)

*"Play some music on my Mac."* ... *"Louder."* Louder what? A person knows. This page shows how Rowlet knows.

## What it is told with every sentence

| | What is in it | Example |
|---|---|---|
| **1. Right now** | every device with its state, what plays, what is connected, the timers, the time | "The soundbar and the Mac are connected. It plays music from YouTube now" |
| **2. What short wishes mean now** | Rowlet works it out itself, before the model hears you | "Louder, quieter: the soundbar, because the music comes out of it" |
| **3. The last hour** | what was said, what was done, what happened by itself, what is open on the Mac | "12:40 Person: play some music. You did: music on the Mac" |
| **4. Notes for good** | only what you asked for | "The plants get water on Sunday" |

That is about 1,000 tokens in total. The last talks are there in full, older ones shorter. **After one hour they are gone:** every minute everything older is deleted.

It all lies in Rowlet's own memory, not in a cloud.

## Why every talk is a new one

The first version kept one long talk open with Google. That was worse in every way:

| | One long talk | A new talk with a short memory |
|---|---|---|
| Size of one question | 14,700 tokens, then 19,500, and more each time | about 4,500, always |
| Questions a minute with the free key | 3 to 4 | about 13 |
| Old mistakes | stay | gone. What is true right now counts |

It costs no time, because the line for the next talk opens right after the last one.

## Timers

<img src="../images/timers.gif" width="100%" alt="Three timers. One gets more time, one disappears because its goal is reached">

| Rule | |
|---|---|
| Many at once | up to 32. Each has a number, a name, a time and a reason |
| Four kinds | an alarm, a reminder that is spoken, a task for a device, a task for the Mac |
| Each by itself | "10 more minutes for the tea", "rename it", "delete the rice timer" |
| They last | saved through a restart and a power cut. Up to 10 minutes too late they still run, later they are reported as missed |
| They know their goal | the AC is off already, by voice, remote or phone? Then "AC off in 30 minutes" disappears. Alarms and named timers never disappear by themselves |
| It does not guess | "stop the timer" with two running ones: it asks which one |

## What is on?

Infrared goes one way, so nobody tells Rowlet if a device obeyed. It puts together what it can know, and also how sure it is:

| Source | What it says |
|---|---|
| its own signal and the beep of the AC | the AC did it: **sure** |
| its own signal without a beep | **not sure** |
| a real remote was used in the room | it reads the signal, so it knows |
| the AC beeps, but Rowlet saw no signal | somebody used the remote somewhere else: **not sure** any more |
| the Mac is connected to the soundbar | the soundbar is on: **sure** |
| you say it | "the AC is off already": it believes you |
| the noise of the room | a steady blowing tells that the AC runs. Next to a loud fan it says honestly that it cannot tell |

*"Is the AC on?"* gets an honest answer: *"I think so"*, if it is not sure. For devices with only one power button it asks before it presses, instead of switching the wrong way.

## Success rate

| Test | Result |
|---|---|
| Short sentences with the real models, in 8 situations | 37 of 37, and 40 of 41 |
| [64 situations from real life](../tools/timers-test/SITUATIONS.md) with timers and devices | 64 of 64 |
| 100,000 made-up days: 1.2 million events, 241,878 timers rang | none twice, none lost. 29,489 disappeared because their goal was reached |

Try it: `tools/bench/run.sh 8-memory` and `tools/timers-test/run.sh`.
