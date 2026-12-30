# The phone app

[← back to the start](../README.md)

For Android 8 or later. Kotlin and Jetpack Compose, 2.8 MB.

<img src="../images/phone-app.jpg" width="100%" alt="Five pages of the app">

| Page | What it is for |
|---|---|
| **Rowlet** | the live face, which model answers, who works on the Mac, how much of the limits is left, and a button to hold and talk |
| **Remote** | AC, soundbar, timers, music, and Rowlet's own loudness, by hand |
| **Last hour** | what you said, what it did. Older talks are deleted |
| **Inside** | what it heard last, how fast it was, Wi-Fi, noise in the room, memory, and the notes of the last hour |
| **Check-up** | tests every part and says what is missing, in plain words. How sensitive "Lexa" is, and new versions of Rowlet |

**Silent mode:** a wish from the phone is done without a sound in the room, for when somebody sleeps there.

## Timers, notes, sensitivity

<img src="../images/phone-app-2.jpg" width="100%" alt="Three pages: a timer that rings with a big stop button, the notes of the last hour, and the check-up with a new version and the sensitivity">

- **Timers:** a tap on the timers card shows all of them. Give one more or less time, rename it, delete it, or start a new one. A timer that rings has a big **Stop**.
- **Notes of the last hour:** what Rowlet heard and did, and why it stayed quiet. They lie in your own database and are deleted after one hour.
- **How sensitive is Lexa:** careful, normal or very sensitive. The change is signed and works after some seconds, without a new program.
- **A small "?"** stands at a device when Rowlet is not sure if it is on. A tap asks you.
- **New versions:** [updates over the internet](15-updates.md), only after your tap or your spoken yes.

## Eight widgets

<img src="../images/widgets.jpg" width="100%" alt="The widgets on a home screen, dark and light">

The face with the last answer, a remote for everything, AC, soundbar, music, timers, limits, and a talk button. They follow the size you give them, and light or dark. If Rowlet cannot be reached, they say so and keep the last values.

## At home and away

| | At home | Away |
|---|---|---|
| Way | home Wi-Fi, directly to Rowlet | through a Firebase database, which both sides call |
| Speed | 0.055 s for the state | 0.3 s for a command and its answer |
| Open ports at home | none | none |

**Only your phone.** You connect it once, at home. Then both sides have a common key, and every command carries a signature, a time and a number that is used only once. A second phone replaces the first.

| Attack | What happened in the test |
|---|---|
| a stranger reads or writes in the database | refused in all 6 places |
| a command with a wrong signature | refused |
| the same command sent twice | done only once |
| a command that is older than 60 seconds | refused |
| the line breaks in the middle of a command | done once, not twice. Back after 0.23 s |

## The phone as a second body

If you allow it, wishes can use the phone too: *"where is my phone?"* (it rings), its battery, the torch, and places: *"switch on the AC when I am 2 km from home"*. Your position never leaves the phone. Only the words "home, 2 km" do.

Not finished: "what is this?" with the camera. The button stays hidden until it works.

## The same face

The face program of the device runs inside the app, as C++. Rowlet sends a snapshot of 860 bytes, and the phone goes on from there. [More](06-the-face.md#the-same-face-on-the-phone)

## Build it

You need JDK 21, the Android SDK (platform 35), NDK 27.2 and CMake 3.22.

```bash
cd android-app
gradle :app:testDebugUnitTest :app:assembleDebug
adb install app/build/outputs/apk/debug/app-debug.apk
```

**At home it works right away:** open the app in the same Wi-Fi as Rowlet.

**For the way over the internet** you need your own Firebase project (the free plan is enough):

1. Create a project with a Realtime Database, and switch on anonymous sign-in.
2. Load the rules: `firebase deploy --only database --project YOUR-PROJECT`. They let in one Rowlet and one phone, and nobody else.
3. Give Rowlet the address and the key of the database, and connect the phone at home: Settings, **Pair on home Wi-Fi**.

`fake/server.mjs` is a pretend Rowlet, for trying the app without the device: `PORT=18080 node fake/server.mjs`.

## Success rate

| Test | Result |
|---|---|
| Start of the app | 0.12 s |
| Pictures that came too late while the face moves | 0.67 % |
| Buttons of the widgets | 12 of 12 |
| Signature, copies, old commands | 8 of 8 |
| Over the internet, with strangers | 9 of 9 |
| Line cut, new phone | 5 of 5 |
