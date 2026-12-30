# 64 situations from real life

Every line is checked by `test_situations.cpp`. Run it with `./run.sh`. "THEATRE" is the soundbar.

| # | Time | What is on | What the person says or does | What a clever person in the room does |
|---|---|---|---|---|
| 1 | 07:00 | All off (unknown) | Sets alarm "Wake up" at 07:30 | Creates ALARM timer surviving restart and >1h |
| 2 | 07:02 | All off | Adds "Coffee" reminder in 10 min | Creates REMINDER timer alongside Wake up |
| 3 | 07:05 | All off | Adds "Eggs" alarm in 4 min | 3 independent timers coexist |
| 4 | 07:06 | All off | "Rename eggs to boiled eggs" | Edits only Eggs timer name |
| 5 | 07:07 | All off | "Two more minutes on boiled eggs" | Adds +120s only to Boiled eggs |
| 6 | 07:08 | All off | "Cancel coffee" | Removes only Coffee; others untouched |
| 7 | 07:10 | All off | Boiled eggs finishes ringing, "stop the timer" | Stops ringing timer first, not Wake up |
| 8 | 07:12 | All off | "List timers" | Shows Wake up with words and why |
| 9 | 07:15 | All off | "AC on at 24" (own IR + beep) | AC ON 24, SURE (OWN_IR_BEEP) |
| 10 | 07:20 | AC on 24 (SURE) | "AC off in 1 hour" | Adds DEVICE AC:OFF timer |
| 11 | 07:25 | AC on 24 (SURE) | "Actually AC off in 30 minutes" | Replaces old AC:OFF timer and says so |
| 12 | 07:26 | AC on 24 (SURE) | "AC on at 2 pm" | Opposite goal AC:ON stands side by side with AC:OFF |
| 13 | 07:30 | AC on 24 (SURE) | Uses LG remote to turn AC OFF | AC OFF SURE (REMOTE_IR); AC:OFF removed, and the person is told. AC:ON stays |
| 14 | 07:35 | AC off (SURE) | "AC on 25" | AC ON 25 SURE |
| 15 | 07:36 | AC on 25 (SURE) | "AC to 26 in 1 hour" | Adds AC:26 timer |
| 16 | 07:40 | AC on 25 (SURE) | Turns AC off with LG remote | AC:26 removed (no longer makes sense: do not switch AC on) |
| 17 | 07:45 | AC on 24 (SURE) | Turns AC to 26 with LG remote while AC:26 timer exists | AC:26 removed (goal reached earlier) |
| 18 | 08:00 | AC on 24 (SURE) | Phone sets `timer add\|1800\|Tea` | Old phone form still works; named ALARM added |
| 19 | 08:05 | AC on 24 (SURE) | Phone sets `timer add\|3600\|\|AC\|off` | New phone form adds DEVICE AC:OFF |
| 20 | 08:10 | AC on 24 (SURE) | Phone edits Tea: `{"delta_s":300,"name":"Green tea"}` | Edits only Tea timer |
| 21 | 08:12 | AC on 24 (SURE) | Phone switches AC OFF | AC OFF SURE; AC:OFF removed |
| 22 | 08:15 | AC off (SURE) | Timer "Nap" for AC off, but the AC is off already | A name does not protect a task that is done: removed, and the person is told |
| 23 | 08:20 | All off | Alarm "Medicine" set for 09:00 | Alarm is NEVER auto-removed by device changes |
| 24 | 08:30 | AC off (SURE) | "AC band kar do 1 ghante mein" (Hindi/English) | Adds AC:OFF (replaced if duplicate) |
| 25 | 08:35 | AC on 24 (SURE) | "AC band" right after setting timer | Turns AC off and removes AC:OFF |
| 26 | 08:40 | AC on 24 (SURE) | AC beeps, NO IR seen | AC becomes NOT_SURE (AC_BEEP_UNKNOWN) |
| 27 | 08:42 | AC NOT_SURE | AC:OFF timer exists during unknown beep | Must NOT auto-remove timer when state is NOT_SURE |
| 28 | 08:45 | AC NOT_SURE | "Is the AC on?" | Answers honestly: not sure (I heard a beep without seeing a remote) |
| 29 | 08:46 | AC NOT_SURE | "Switch AC off" | Sends absolute LG OFF command anyway (safe, no harm) |
| 30 | 08:50 | AC off (SURE) | "AC to 22, no, 24" (self-correction) | Stores/acts on final value 24 |
| 31 | 09:00 | AC off | 22 independent alarms added at once | Supports >=20 timers (up to 32) |
| 32 | 09:05 | 22 alarms | "Delete all alarms" | Deletes only ALARM kind; keeps DEVICE/MAC timers |
| 33 | 09:10 | Multiple timers | "Stop the timer" (none ringing, >1 active) | Does NOT guess; asks one short question with names |
| 34 | 09:15 | 1 timer left | "Stop the timer" | Stops the only running timer |
| 35 | 09:20 | AC on, boAt unknown | "Switch on boAt" | Refuses to blindly toggle when UNKNOWN/NOT_SURE |
| 36 | 09:22 | boAt unknown | Person says "boAt is off already" | Believes person (SURE OFF), now safe to toggle ON |
| 37 | 09:25 | boAt off (SURE) | Rowlet presses boAt power toggle ON | boAt becomes PROBABLY ON (OWN_IR) |
| 38 | 09:30 | boAt PROBABLY ON | Mac connects by Bluetooth to boAt | boAt upgraded to SURE ON (MAC_BT) |
| 39 | 09:35 | boAt SURE ON | "Switch boAt on" again | Does NOT press toggle (already ON) |
| 40 | 09:40 | boAt SURE ON | User sets "boAt off in 1 hour" | Adds THEATRE:OFF timer |
| 41 | 09:45 | boAt SURE ON | User turns boAt off with remote (seen) | boAt PROBABLY OFF; THEATRE:OFF removed |
| 42 | 09:50 | boAt PROBABLY OFF | Mac loses Bluetooth connection while awake | boAt PROBABLY OFF (MAC_BT) |
| 43 | 09:55 | boAt SURE ON | Mac goes to sleep (offline, NOT gone) | Does NOT falsely mark boAt off |
| 44 | 10:00 | boAt UNKNOWN | Remote toggle seen from unknown | boAt stays NOT_SURE (cannot know direction of toggle) |
| 45 | 10:05 | boAt NOT_SURE | "Switch boAt off" | Refuses to press toggle blindly; asks once |
| 46 | 10:10 | Mac plays music | "Stop music in 20 minutes" | Adds MAC:STOP timer with `saw_active=true` |
| 47 | 10:15 | Mac plays music | User pauses music manually on Mac | MAC:STOP timer removed automatically |
| 48 | 10:20 | Mac paused | "Pause music in 30 min" set while paused | Does NOT immediately delete before music is seen playing |
| 49 | 10:25 | Mac plays + paused | "Play music at 6" AND "pause music at 2" | Opposite MAC goals coexist side by side |
| 50 | 10:30 | AC NOT_SURE, quiet room | Room steady noise learned from >=6 ON & OFF samples | Promotes AC NOT_SURE -> PROBABLY ON/OFF (SOUND_ROOM) |
| 51 | 10:35 | AC NOT_SURE, loud fan | Ceiling fan louder than AC masks noise | Honestly refuses prediction; stays NOT_SURE |
| 52 | 10:40 | AC SURE OFF | Room noise looks like AC ON | Never overrides SURE state with room sound |
| 53 | 11:00 | 3h timer set at 08:00 | Talk memory 1-hour sweep runs | Timer STILL present with full words & why (>1 hour rule) |
| 54 | 11:30 | Timer set 1h ago | "Make it 20" (edit time) | Updates end time cleanly |
| 55 | 11:35 | Timer active | "Actually remind me about laundry instead" | Updates goal/name independently |
| 56 | 12:00 | AC on, beep missing | Rowlet sends AC OFF, normally beeps, no beep | AC becomes NOT_SURE (OWN_IR) |
| 57 | 12:10 | AC on, never beeps | Rowlet sends AC OFF, no beep history | AC becomes PROBABLY OFF (OWN_IR) |
| 58 | 12:30 | Power cut (5 min) | Timer became due 5 min ago during outage | Still fires on boot (<=10 min grace) |
| 59 | 12:45 | Power cut (25 min) | Timer became due 25 min ago during outage | Dropped on boot, reported once in missed list |
| 60 | 13:00 | Restart | AC was SURE ON before restart | Restored as PROBABLY ON (could have changed during cut) |
| 61 | 14:00 | Half sentence / ambiguous | "Stop the... uh..." with 2 timers ("Tea", "Milk") | Asks short question with names ("Tea, Milk?") |
| 62 | 15:00 | Falling asleep | "Good night, AC off in 45 min, wake me at 7" | Both DEVICE AC:OFF and ALARM 07:00 coexist |
| 63 | 16:00 | Same timer polled twice | `pop_due()` called twice at same timestamp | Timer fires strictly once, never twice |
| 64 | 23:55 | Delete all | "Cancel all timers" | Clears everything cleanly and sets flash dirty once |
