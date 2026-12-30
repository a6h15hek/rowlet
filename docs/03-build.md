# Build it

[← back to the start](../README.md) · before: [Hardware](02-hardware.md) · next: [Program](04-program.md)

## Safety first

1. **Unplug before you move a wire.**
2. **Never connect USB and the 12 V adapter at the same time.** To load a program by cable: adapter out, USB in, load, USB out, adapter in.
3. **12 V on the ESP32 destroys it.** 12 V goes only from the power jack to the converter.
4. Measure 5.0 to 5.3 V at the converter **before** anything else is connected to it.
5. The adapter stays closed. Inside is mains voltage.
6. When you saw the old board: router unplugged, glasses and a dust mask on, window open. The dust of circuit boards is bad for your lungs.
7. The capacitor has a plus and a minus. The wrong way round it can burst.

You need: a multimeter with a beep, a small saw, a soldering iron, a 3 mm drill bit, electrical tape and foam tape.

## 1. Test everything on the table

Build the whole circuit on a breadboard first. A fault is easy to find there, and hard to find in the case.

<img src="../images/table.jpg" width="100%" alt="The whole circuit on the table with real parts">

| Check | Right |
|---|---|
| unplugged, beep test: 5 V to minus, 3.3 V to minus, 5 V to 3.3 V | all silent |
| plugged in: 5 V line | 5.0 to 5.3 V |
| plugged in: 3.3 V line | 3.2 to 3.4 V |
| the display, the light, both microphones, the speaker, the receiver | each one works |
| infrared LEDs, seen through a phone's camera | they glow when something is sent |

## 2. The frame

1. Take the heat sinks off the old board and cut it, so that a frame stays: the edge with the ports and buttons, and the corner with the light.
2. File the edges. **Check at the power jack:** no beep between plus and minus.
3. Six wires start here: two from the power jack, two from each button.
4. Electrical tape over all bare metal, before anything is mounted.

## 3. Everything in its place

<img src="../images/inside.jpg" width="100%" alt="Rowlet without its cover, from all sides. Computer model">

| Part | Where |
|---|---|
| ESP32 | on the frame, antenna down, plugs reachable |
| amplifier with the capacitor, infrared board | next to it |
| converter | on the back of the frame |
| speaker | hangs below the top disc on four long screws, so its sound goes up and down |
| display | on two screws, tilted by 45° |
| two microphones | flat in the foot, the tiny hole looks **down**, foam tape around it |
| front light | behind the old light guide |

| The small infrared board | The microphones | The display and the LEDs |
|---|---|---|
| [<img src="../images/infrared-board.jpg" width="270" alt="Infrared board with three transistors">](../images/infrared-board.jpg) | [<img src="../images/microphones.jpg" width="190" alt="Where the microphones sit">](../images/microphones.jpg) | [<img src="../images/top.jpg" width="230" alt="The finished top">](../images/top.jpg) |

**Why the microphones look down:** they need a closed channel to the outside, or they hear the speaker inside the case. The slots in the foot are that channel. All other slots get closed with foam tape.

**Why the speaker hangs:** foam tape between speaker and frame. Without it every loud word shakes the microphones.

## 4. Aim the infrared LEDs

One flat to the soundbar, one tilted up to the AC, one straight up to the ceiling. [The angles](08-infrared.md#aim-the-three-leds)

## 5. The cover goes on

Beep test once more, then the adapter, then the cover. Now it gets [its program](04-program.md).
