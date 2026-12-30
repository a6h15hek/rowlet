# Infrared: the AC, the soundbar and every other remote

[← back to the start](../README.md)

**One rule decides everything:** if you can see the front of a device from Rowlet, the signal can reach it. Walls, cupboards and thick curtains block it.

## Aim the three LEDs

All three send the same signal at the same time, in three directions.

<img src="../images/infrared-room.png" width="100%" alt="How infrared reaches the soundbar and the air conditioner, from above and from the side">

| LED | Points at | How |
|---|---|---|
| **A** | the soundbar or TV | flat |
| **B** | the air conditioner | tilted up |
| **C** | the ceiling | straight up, a weak helper when somebody walks through a beam |

| The AC is this far away | LED B points up by |
|---|---|
| 2 m | 32° |
| 3 m | 23° |
| 4 m | 17° |
| 5 m | 14° |

For an AC at a height of 2.2 m and Rowlet on a table. Five degrees beside the target cost almost no range.

**See if they work:** point the front camera of a phone at them and send something. They glow white or purple.

## Teach it a remote

- **"Lexa, learn the soundbar remote."** The display names one button after the other: PRESS POWER, PRESS MUTE, PRESS VOLUME UP. You press each one once, about 10 cm in front of Rowlet.
- **"Lexa, learn the button bass up."** One single button.

From then on every button works by voice, and it also understands *"I want to hear the words of the song better"*. The buttons survive a power cut. Keep a copy: `curl http://rowlet.local:8080/codes > my-remotes.txt`.

Rowlet also **watches**: if somebody uses the real remote, it reads the signal and knows the new state.

## The AC speaks its own language

An AC remote does not send "one degree warmer". It sends everything at once: on, cool, 24 degrees, fan speed. So Rowlet has to know the language of the brand.

**LG is built in,** with everything the remote can do: temperature, modes, five fan speeds, swing, the direction of the air, the strength and the light. The table of all signals is in [`lg.h`](../firmware/components/rowlet/lg.h).

**Another brand:** teach it the presses you need as single buttons, for example "learn the AC button 24 degrees". For the full control the language of your brand has to be written like `lg.h`.

## The AC answers, and Rowlet listens

Infrared goes one way. But this AC beeps when it has understood. Rowlet listens for exactly this beep:

| | |
|---|---|
| When | 0.1 to 0.25 s after the signal. Measured: 136 to 144 thousandths of a second |
| Tone | 2,000 or 2,350 Hz |
| How clear | 44 to 55 dB above the noise at this tone |
| No beep | it sends again, up to four times, and then says that it did not work |

It learns the tones and the loudness of your AC by itself, from its own commands. So a voice or another machine is not taken for it.

*"Lexa, test the signal"* sends ten times in a row and counts the beeps. That is how you find the best place for it in one minute.

## The soundbar

| Measured | |
|---|---|
| One press of "volume up" | 2 to 3 dB |
| From the loudest to silent | about 21 presses |
| Shortest pause between two presses | 150 ms. Rowlet waits 200 ms, or eight quick presses count as one |

After switching on it always starts with 25 percent, never louder. When the Mac is connected to it, Rowlet uses no infrared for the loudness: the soundbar then follows the Mac exactly.
