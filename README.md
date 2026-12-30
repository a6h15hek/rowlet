<p align="center">
  <img src="images/hero.gif" width="100%" alt="Rowlet, a white round tower with a small display on top. Its big eyes look around. Somebody says: Lexa, it is so hot in here. The display shows 24 degrees, Rowlet answers: AC on, 24 degrees, boss.">
</p>

# Rowlet: a voice assistant with a face

**I built it myself.** Rowlet lives in the body of an old Wi-Fi router. It listens to the name "Lexa", talks back, and switches the things in the room. Its face shows what it feels.

You talk to it as to a person. *"It is so hot in here, Lexa"* is enough, and the air conditioner comes on.

[What it can do](#what-it-can-do) · [How it works](#how-it-works) · [The apps](#the-apps) · [Success rates](#does-it-really-work) · [Inside](#what-is-inside) · [Build it](#build-your-own) · [All guides](#all-guides)

## It has a face

These are not drawings. It is the program that runs on the device:

<img src="images/faces.gif" width="100%" alt="Sixteen faces: waiting, listening, thinking, speaking, happy, in love, laughing, proud, curious, surprised, confused, sad, dancing to music, sleepy, asleep, offline">

And when nobody needs it, it plays. It has [55 little scenes](docs/06-the-face.md#when-it-is-bored) like these:

<img src="images/games.gif" width="100%" alt="Twelve games on the display: fishing, juggling, building a tower, reading, chewing gum, playing a console, lifting weights, a magnifying glass, a selfie, eating a biscuit, a fly, drawing in the fog">

## What it can do

| You say | What happens |
|---|---|
| "Lexa, set the AC to 24" | infrared goes out, the AC beeps, Rowlet hears the beep. No beep: it sends again |
| "Play some music on the soundbar" | switches the soundbar on, connects the Mac to it, plays |
| "Louder" | knows which device you mean: the one that makes the sound now |
| "It is so hot in here, Lexa" | the name may also come last |
| "Tea in 5 minutes, and switch the AC off in half an hour" | two timers, each by itself |
| "Do I need an umbrella today?" | looks at the weather for your town |
| "Close Chrome and switch off the soundbar" | one wish for the Mac, one by infrared |
| "Learn the soundbar remote" | names one button after the other, you press them, it knows them for good |
| "Let's talk" | a real talk. You don't have to say its name, and you can interrupt it |

[More examples](docs/12-examples.md)

## How it works

<img src="images/talk.gif" width="100%" alt="One command, second by second: it hears its name, the voice goes out while you speak, the sentence is over, Gemini decides, infrared goes out and the AC beeps, Rowlet answers after about 1.8 seconds">

The name is found by a small network on the chip itself. **As long as nobody says the name, whistles or presses the button, no sound leaves the device.** After it, your voice goes to Google's Gemini, which hears the voice itself, chooses an action and speaks the answer.

<img src="images/system.gif" width="100%" alt="Rowlet in the middle. It talks with you, with Google Gemini, by infrared with the air conditioner, the soundbar, TV and fan, over the home Wi-Fi with the Mac app and its Chrome extension, and with the phone app, directly at home or through Firebase when you are away">

[From your voice to the answer, in detail](docs/01-how-it-works.md)

### It knows what you mean

Rowlet remembers one hour: what you said, what it did, what is on, what plays. So you can speak short. A timer rings until you say the name. If it has a task, Rowlet says a sentence first and then does it, and it knows when the task is done already:

<img src="images/timers.gif" width="100%" alt="Three timers: tea, AC off, rice. The tea timer gets ten more minutes. Then somebody switches the AC off with its own remote, and the AC timer disappears because it is not needed any more">

[Memory, timers and what is on](docs/07-memory-and-timers.md)

## The apps

### Android

<img src="images/phone-app.jpg" width="100%" alt="Five pages of the phone app: Rowlet with its face, the remote control, the last hour, inside, check-up">

The face on the phone does the same as the one in the room, at the same moment. At home the phone talks directly with Rowlet. Away from home every command is signed, and only your phone is allowed.

**Eight widgets** for the home screen, light and dark:

<img src="images/widgets.jpg" width="100%" alt="Widgets on the home screen: the face with the last answer, a remote for AC, soundbar and music, timers, limits, and a talk button">

[The phone app](docs/10-phone-app.md)

### Mac

<img src="images/mac-app.jpg" width="100%" alt="The Mac app: two small eyes in the menu bar, its menu, the list of checks, the choice between Claude and Gemini, and a window that asks before a new step">

Two eyes in the menu bar. With them Rowlet can play music, open and close things and look something up on the Mac. Claude or Gemini does the work there. If one has reached its limit, the other one takes over.

### Chrome

<img src="images/music.gif" width="100%" alt="Four wishes and one browser tab: play Midnight City, pause, go on, something calm. The same tab is used every time">

A tiny extension that only touches YouTube. Pause takes less than 10 thousandths of a second, and there is never a second music tab.

[Mac app and Chrome extension](docs/09-mac-app.md)

## Does it really work?

<img src="images/score.png" width="100%" alt="Bars with the share of tries that were right. The name first: 61 of 61. The name last after a pause: about 90 percent. Without a pause, a real voice: 20 of 20 in a quiet room and next to a fan, 0 of 5 with loud music. Short wishes: 37 of 37 and 40 of 41. Sentences next to a loud fan: 6 of 8. Music on YouTube: 20 of 20. Timers: 64 of 64. Widgets: 12 of 12">

**The hardest one:** the name right behind a sentence, without a pause. A real voice started it 0 times of 25 at first, because [the network for it was never switched on](docs/14-lessons.md#an-ear-that-was-never-switched-on), then 8, and with a new network now **20 of 25**: all 20 in the quiet room and next to the fan, and none of the 5 with loud music. The music is next.

| How fast | |
|---|---|
| Rowlet knows its name | 0.05 s after you said it |
| First word of an answer | about 1.1 s after your sentence went out |
| The AC answers with its beep | 0.14 s after the infrared signal |
| Pause and go on, music on the Mac | 0.003 to 0.011 s |
| A song by its name, search included | 1.0 to 4.4 s |
| A command from the phone over the internet, and back | 0.3 s |
| Updates stopped at 1,000 random places (on a computer): left without a program | 0 |

[All numbers, and how they were measured](docs/11-numbers.md)

## What is inside

<img src="images/open.gif" width="100%" alt="The white cover lifts off, the parts move apart and get names: display, infrared LEDs, speaker, old buttons, ESP32-S3, infrared drivers, amplifier, old ports, front light, power">

- **The brain is one small chip:** an ESP32-S3 with 8 MB of extra memory. No Raspberry Pi and no server. Rowlet itself uses the free version of Gemini.
- **The router gives the rest:** the white cover, the black frame, the ports, two buttons, the light and the 12 V adapter. Its own board is cut into the frame that holds the new parts.
- **The cover has no new hole.** From outside it is still a router, with eyes.

[Parts, pins and every wire](docs/02-hardware.md)

## Build your own

| Step | Guide |
|---|---|
| 1. Get the parts, check the pins | [Hardware](docs/02-hardware.md) |
| 2. Wire it on the table, measure, then build it into the case | [Build](docs/03-build.md) |
| 3. Fill in your town, build the program, load it, give it your free Gemini key | [Program](docs/04-program.md) |
| 4. Teach it your remotes | [Infrared](docs/08-infrared.md) |
| 5. If you want: Mac app, phone app | [Mac](docs/09-mac-app.md), [Phone](docs/10-phone-app.md) |

**You can also try it without the hardware.** The bench runs the real program on a Linux computer, with a pretend Google, a pretend AC that beeps and a pretend Mac:

```bash
cd tools/bench
./run.sh                 # shows the 14 scenes
./run.sh 8-memory        # plays one: "louder", "set it to max", "and tomorrow?"
```

## All guides

| | |
|---|---|
| **Understand it** | [How it works](docs/01-how-it-works.md) · [The name "Lexa"](docs/05-the-name.md) · [The face](docs/06-the-face.md) · [Memory and timers](docs/07-memory-and-timers.md) · [Privacy and safety](docs/13-privacy.md) |
| **Build it** | [Hardware](docs/02-hardware.md) · [Build](docs/03-build.md) · [Program](docs/04-program.md) · [Infrared](docs/08-infrared.md) |
| **Use it** | [Examples](docs/12-examples.md) · [Mac and Chrome](docs/09-mac-app.md) · [Phone](docs/10-phone-app.md) · [Updates](docs/15-updates.md) |
| **Look closer** | [All numbers](docs/11-numbers.md) · [What I learned](docs/14-lessons.md) |

## What is in this repository

| Folder | What it is |
|---|---|
| [`firmware/`](firmware) | Rowlet's own program for the ESP32-S3 (C++, ESPHome), and the two networks that know its name |
| [`android-app/`](android-app) | the phone app (Kotlin, Jetpack Compose), with the same face program inside |
| [`mac-app/`](mac-app) | the Mac app (Swift, Node.js) and the Chrome extension in [`mac-app/chrome`](mac-app/chrome) |
| [`tools/bench`](tools/bench) | the real program on a computer, with pretend devices |
| [`tools/timers-test`](tools/timers-test) | 64 situations from real life and 100,000 random days for the timers |
| [`tools/lexa`](tools/lexa) | how the networks for the name were trained |
| [`tools/faces`](tools/faces) | plays the face on your computer. The films on this page were made with it |
| [`docs/`](docs), [`images/`](images) | guides and pictures |

## State of the project

| Works | Being built | Ideas |
|---|---|---|
| name first or last, whistle and button<br>talk, answers, weather, news<br>AC, soundbar, learned remotes<br>timers, one hour of memory<br>Mac app, Chrome extension<br>phone app with widgets | the name at the end while music plays<br>notes, settings and updates over Firebase<br>live voice and camera through the phone | laughing along when somebody laughs<br>lights and fan at the wall switch |

## Open source

Rowlet is open source under the [MIT licence](LICENSE): use it, change it, share it, also in your own products. Only keep the notice. Ideas, questions and changes are welcome as [issues](https://github.com/a6h15hek/rowlet/issues) and pull requests. A good first one: the control language of your own AC, like [`lg.h`](firmware/components/rowlet/lg.h).

Two parts belong to others and keep their own licence: the echo remover in `echo_speex.c` (BSD) and the letters of the font Nunito (SIL Open Font License). And if you hand out a finished firmware file: ESPHome's program is inside it, and that is [GPLv3](https://github.com/esphome/esphome/blob/dev/LICENSE).

## Thanks

Rowlet stands on the work of others: [ESPHome](https://esphome.io) and [microWakeWord](https://github.com/kahrendt/microWakeWord), the echo remover of [Speex](https://www.speex.org) (BSD licence, at the top of `echo_speex.c`), the font [Nunito](https://fonts.google.com/specimen/Nunito) (SIL Open Font License), [Google Gemini](https://ai.google.dev), [Open-Meteo](https://open-meteo.com), and [Piper](https://github.com/OHF-Voice/piper1-gpl) for the training voices. Claude and Google's Antigravity helped to write the code.

The pictures of the device are computer models of the real one. The pictures of the apps show the real apps with made-up values.
