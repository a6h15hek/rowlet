# The bench: Rowlet's program on a computer

Runs the real program from [`firmware/components/rowlet`](../../firmware/components/rowlet) on a Linux computer. Google, the remote controls, the AC and the Mac's Claude are pretend ones. So every change can be tried before it goes onto the board.

```bash
./run.sh              # shows the scenes
./run.sh 8-memory     # plays one
```

| Scene | What it tries |
|---|---|
| `1-buttons-and-weather` | a question, a button that is not known yet, learning it, a wrong alarm |
| `2-talk-mode-and-limits` | a real talk, interrupting, a model that has reached its limit, a line that breaks, timers, notes |
| `3-whistle` | a whistle instead of the name |
| `4-loudness-of-the-theatre` | the loudness as a number, learning a whole remote |
| `5-ac-beep` | an AC that beeps always, every second time, or never |
| `6-mac-questions-and-stop` | the Mac asks for a click, a long task is stopped |
| `7-home-theatre` | "play it on boAt": switch on, connect, louder, back to the Mac |
| `8-memory` | "louder", "set it to max", "and tomorrow?" |
| `9-right-loudness` | a loudness without the name of a device goes to the one that makes the sound |
| `10-who-does-what` | the model gives a wish to the wrong place: the Mac gets no infrared wish, and the other way round |
| `11-numbers` | "volume to 30", "louder by 10": exactly this number, whatever the model makes of it |
| `12-timers` | music that stops by itself, the home theatre off after some time, an alarm with music |
| `13-on-off-connect` | on, still off, play there, off, connect again |
| `14-bell-and-sentence` | a timer that rings until the name stops it, a sentence before a task is done, a timer that is cancelled because somebody did its task, a reminder |

A scene is two files: the `.txt` says what happens in the room, the `.json` what the pretend Google answers.

Afterwards look into `out/`: `notes.txt` is what Rowlet wrote down, `told.txt` is word by word what the model was told, `google.txt` what the pretend Google saw, `mac/session.log` the notes of the Mac.

You need g++, OpenSSL (`libssl-dev`), Python 3 with numpy, and Node.js. All sounds are made up by `sounds.py`. There is nobody's voice in here.

`python3 test_update_bench.py` tries updates over the internet against a pretend database: wrong key, broken and missing pieces, no internet, little memory, the yes by voice, the first start and the way back. Start `./run.sh` with any scene once before, it builds the program.
