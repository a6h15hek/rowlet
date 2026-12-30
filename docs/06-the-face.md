# The face

[← back to the start](../README.md)

Two eyes and sometimes a mouth, on a display of 128 × 64 dots. They are drawn new 25 times a second.

<img src="../images/faces.gif" width="100%" alt="Sixteen faces">

There are 31 moods. The first ones say what Rowlet is **doing**, so that you never have to wonder: waiting, noticed you, listening, thinking, speaking, sending, learning, ringing, microphones off, offline, limit reached, asleep. The others say what it **feels** for a moment.

| When | The face |
|---|---|
| you say its name | the eyes get big and look at you |
| you speak | small bars move with your voice |
| something worked | proud or happy |
| you say "well done" | hearts |
| a loud noise | it is frightened, then looks where it came from |
| 16 degrees | it freezes |
| music plays | headphones, and it dances to the beat that it hears |
| people talk, but nobody called it | one ear listens. Nothing leaves the device |
| night, nobody there | it yawns, gets sleepy and dreams |

## What changes is shown big

For four seconds, next to the smaller eyes: the temperature, the loudness, the mode, or which button to press while it learns a remote.

<img src="../images/hero.gif" width="100%" alt="The display shows 24 degrees">

## When it is bored

After a while without anybody it starts to do something: 55 little scenes, by chance, and never the last ones again. At night there are fewer, and quieter ones.

<img src="../images/games.gif" width="100%" alt="Twelve games">

Some more: pong against itself, a yo-yo, a paper plane, soap bubbles, a mouse that runs by, a cup of tea, stars at night, fireworks at New Year.

## The front light

One small coloured LED behind the old light of the router says the same as the eyes, for when you are across the room:

<img src="../images/status-light.png" width="760" alt="Green: listening. Blue: thinking. Violet: working. Teal: speaking. Magenta: infrared sent. Orange: time is over. Red: microphones off">

## The same face on the phone

The phone runs the **same program**. Rowlet sends a snapshot of everything its face is doing, 860 bytes, about once a second. In between the phone moves the face on by itself, so both do the same at the same time, also the games and the dancing.

## Try it on your computer

[`tools/faces`](../tools/faces) plays the real face from a small script, for example:

```
0 mood idle
1300 mood listen
4000 gauge t AC 24 0.57 -1 2700
4600 mood speak
```

## How it is made

| File | What it does |
|---|---|
| [`face.h`](../firmware/components/rowlet/face.h) | the moods. Every eye has a wanted place, size and shape, and small springs pull it there. That is why it looks alive |
| [`play.h`](../firmware/components/rowlet/play.h) | the games and little scenes |
| [`feel.h`](../firmware/components/rowlet/feel.h) | finds music, its beat, talking and laughing in the sound of the room, on the chip |
| [`canvas.h`](../firmware/components/rowlet/canvas.h) | draws the dots |
