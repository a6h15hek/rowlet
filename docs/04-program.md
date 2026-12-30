# The program: build it, load it, talk to it

[← back to the start](../README.md) · before: [Build](03-build.md) · next: [Infrared](08-infrared.md)

**You need:** a computer with [ESPHome](https://esphome.io) 2026.12.2 or later, a USB-C cable that carries data, and a free key from [Google AI Studio](https://aistudio.google.com).

## 1. Fill in your town

The first lines of [`firmware/rowlet.yaml`](../firmware/rowlet.yaml):

```yaml
substitutions:
  place: "New Delhi, India"           # your town, for the weather and the time
  latitude: "28.61"
  longitude: "77.21"
  people: ""                          # one sentence about who lives here
  call_me: "boss"                     # "OK boss". Empty: not at all
```

Set your time zone a little further down (`timezone:`). The languages it may speak are in the first lines of [`mind.h`](../firmware/components/rowlet/mind.h).

## 2. Build it and load it once by cable

The ESP32 alone, without wires on its pins and without the 12 V adapter:

```bash
cd firmware
esphome run rowlet.yaml
```

The first time takes some minutes.

## 3. Wi-Fi

Join the Wi-Fi **Rowlet setup** with your phone (password `rowlet-setup`) and choose your 2.4 GHz network. Your password stays in Rowlet's own memory and is in no file.

From now on you load new versions without a cable: open `http://rowlet.local`, choose `firmware/.esphome/build/rowlet/build/firmware.ota.bin` under **OTA Update**. If a new version crashes within the first minute, Rowlet goes back to the one before by itself.

> **Never share a built program** if you wrote your Wi-Fi password into `rowlet.yaml`: it is inside the file.

## 4. Give it the key

```bash
curl --data-binary @- http://rowlet.local:8080/key      # paste the key, Enter, Ctrl+D
```

It answers `saved`. Better: keep the key in your computer's keychain and send it from there. On a Mac:

```bash
security find-generic-password -a rowlet -s rowlet-gemini -w | curl --data-binary @- http://rowlet.local:8080/key
```

## 5. Try it

- Two big eyes look around.
- Say **"Lexa, how are you?"**
- Very small at the top of the display stands the model that answers, for example `4-LIVE`.

## The test page

With `tests: "true"` Rowlet answers on port 8080. Everybody in your home network can use it, so set `tests: "false"` when everything works.

| Address | What it does |
|---|---|
| `/log` | the notes of the last minutes: what it heard, how fast it was, what it did |
| `/state` | everything it knows, as JSON. `ears` should be 2: both networks for the name listen |
| `/face` | a snapshot of the face, 860 bytes |
| `/net` | how good the Wi-Fi is, and if packets got lost |
| `/codes` | your learned remote buttons, to keep a copy or to put it back |
| `/hear` | recorded sound (16 bit, 16 000 a second), which Rowlet hears as if somebody said it |
| `/do` | sends one command |

```bash
curl -d "tell what time is it"               http://rowlet.local:8080/do    # the answer comes back as text, without a sound
curl -d 'ac {"on":true,"temp":24,"mode":"cool"}' http://rowlet.local:8080/do
curl -d "timer add|300|Tea"                  http://rowlet.local:8080/do
curl -d "send THEATRE|volume up|1"           http://rowlet.local:8080/do
curl -d "model auto"                         http://rowlet.local:8080/do
curl -d "trial 60" http://rowlet.local:8080/do                              # for a minute the name is only written down: test the ears with recordings
curl --data-binary @sentence.raw http://rowlet.local:8080/hear
```

## Buttons

| Button | Short | 2 seconds |
|---|---|---|
| WPS | talk without the name, or stop an answer | microphones off or on. A red light means nothing is listening |
| RESET | restart | |

## Without the hardware

[`tools/bench`](../tools/bench) runs this program on a Linux computer. You need `g++`, OpenSSL, Python with numpy, and Node.js.
