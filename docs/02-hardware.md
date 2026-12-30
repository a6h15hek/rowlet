# Hardware: parts, pins and every wire

[← back to the start](../README.md) · next: [Build](03-build.md)

<img src="../images/open.gif" width="100%" alt="The cover lifts off and the parts get names">

## New parts

| Part | Number | Job |
|---|---|---|
| ESP32-S3 board, version **N16R8**, pins soldered on | 1 | the computer: two processors with 240 MHz, 16 MB flash, 8 MB extra memory, Wi-Fi |
| Microphone INMP441 | 2 | the ears, one in front, one at the back. The program uses the front one |
| Amplifier MAX98357A | 1 | makes the voice loud |
| Speaker 2 inch, 4 ohm | 1 | the voice |
| Display 1.3 inch OLED, SH1106, I²C | 1 | the face |
| Infrared LED 5 mm, 940 nm | 3 | the remote control, in three directions |
| Transistor BC547 | 3 | one for each infrared LED |
| Infrared receiver TSOP1838 | 1 | learns your remotes, and sees when somebody uses them |
| RGB LED 5 mm, common cathode | 1 | the front light |
| Converter 12 V to 5 V, 5 A | 1 | power for everything |
| Capacitor 1000 µF, 16 V | 1 | keeps the power steady when the voice gets loud |
| Resistors | 4 × 56 Ω, 3 × 1 kΩ, 2 × 22 Ω | for the LEDs and transistors |
| Jumper wires, 20 cm | about 40 | plugs, so nothing has to be soldered on the ESP32 |
| Screws and nuts M3 × 25 | 6 screws, 10 nuts | hang the speaker, hold the display |

**Take the version with 8 MB of extra memory.** The encrypted line, the sound of the last 32 seconds and the notes live there.

## What the old router gives

| Part | Its new job |
|---|---|
| white cover | stays as it is, without a new hole |
| black frame with the ribbed foot | holds everything. The sound goes in and out at the bottom and the top |
| its board, cut into a frame | carries the ESP32, the amplifier and the converter |
| the ports | stay, so the back looks original |
| WPS button | talk or stop. Held for 2 seconds: microphones off |
| RESET button | restarts Rowlet |
| the light guide in front | shows the new coloured LED |
| 12 V adapter | power. Rowlet needs less than 1 A |

Any router body will do if a tube of 8 to 9 cm fits a 2 inch speaker, and if it has a 12 V adapter with **plus in the middle**. A printed case works as well.

<img src="../images/finished.jpg" width="100%" alt="The finished Rowlet from all sides. Computer model">

## Every pin

| Module | Pin | Wire | Goes to |
|---|---|---|---|
| **Converter** | IN + | red | power jack, plus (12 V) |
| | IN − | black | power jack, minus |
| | OUT + | orange | 5 V line: amplifier, ESP32 `5V`, infrared LEDs |
| | OUT − | black | minus line: everything |
| **Both microphones** | VDD | yellow | ESP32 `3V3` |
| | GND | black | minus |
| | L/R, front one | black | minus |
| | L/R, back one | yellow | `3V3` |
| | WS | white | GPIO 4 |
| | SCK | grey | GPIO 5 |
| | SD | purple | GPIO 6 |
| **Amplifier** | VIN, GND | orange, black | 5 V, minus |
| | BCLK | grey | GPIO 15 |
| | LRC | white | GPIO 16 |
| | DIN | purple | GPIO 17 |
| | GAIN, SD | | stay empty |
| **Display** | VCC, GND | yellow, black | `3V3`, minus |
| | SDA | blue | GPIO 8 |
| | SCL | green | GPIO 9 |
| **Infrared receiver** | +, − | yellow, black | `3V3`, minus |
| | S | brown | GPIO 10 |
| **Infrared LEDs** | long legs | orange | 5 V |
| | short legs | white, grey, purple | 56 Ω, then the C leg of a transistor |
| | the three B legs | brown | through 1 kΩ each to GPIO 11 |
| | the three E legs | black | minus |
| **Front light** | red | brown | through 56 Ω to GPIO 12 |
| | green | green | through 22 Ω to GPIO 13 |
| | blue | blue | through 22 Ω to GPIO 14 |
| | longest leg | black | minus |
| **WPS button** | | white, black | GPIO 7, minus |
| **RESET button** | | grey, black | ESP32 `RST`, minus |

**The colour rule:** red is 12 V and goes only to the converter. Orange is 5 V, yellow is 3.3 V, black is minus. Everything else is a signal.

## Every wire in one picture

The parts lie far apart here, so that you can follow each wire. [Open it big](../images/wiring.jpg)

<img src="../images/wiring.jpg" width="100%" alt="Every wire of Rowlet with lifelike parts far apart">

| The ESP32 | The modules | The small parts |
|---|---|---|
| [<img src="../images/pins-esp32.jpg" width="270" alt="Pins of the ESP32">](../images/pins-esp32.jpg) | [<img src="../images/pins-modules.jpg" width="270" alt="Pins of the modules">](../images/pins-modules.jpg) | [<img src="../images/pins-small-parts.jpg" width="270" alt="Legs of transistor, LEDs, capacitor, resistors">](../images/pins-small-parts.jpg) |

**Go by the name printed next to a pin, never by counting.** Boards from other makers can have another order.
