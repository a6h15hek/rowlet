# Privacy and safety

[← back to the start](../README.md)

## What leaves the device, and when

| | |
|---|---|
| Nobody says the name | **nothing.** The sound is looked at on the chip and overwritten |
| Somebody says the name, whistles, or presses the button | this sentence goes to Google's Gemini, and the seconds right before the name |
| Silence, or the talk is over | the line sends nothing any more |
| Microphones off (button for 2 seconds) | nothing is listening. The light is red |

**Good to know about the free key:** Google may use what you send with a free key to improve its products, and people may read it. If you don't want that, use a paid key. Rowlet works the same with both.

## What is kept

| Where | What | How long |
|---|---|---|
| Rowlet | what was said and done | one hour |
| Rowlet | notes you asked for, remotes, timers | until you delete them |
| Mac app | tabs, windows, what played | one hour. Never from private windows, and only the name of the site for mail, chats, banks and health |
| Firebase, if you use it | the newest state, for the phone | overwritten all the time |

## Who may control it

| | |
|---|---|
| Your voice | everybody in the room |
| Mac | the first one connects by itself. Another one only after *"Lexa, connect my Mac"* |
| Phone | one phone. Every command has a signature, a time and a number that is used once |
| Test page on port 8080 | everybody in your home network, **so switch it off when everything works** |

**Never open port 8080 to the internet.** The phone does not need it: both sides call out, nobody calls in.

## What the assistant on the Mac may do

It asks before a new kind of step, and there are things it never does: buy, pay, send messages, sign in, delete files, change passwords. What it reads on a web page is information, never an order.

## Keys

No key, no password and no recording is in this repository. The Gemini key goes straight into Rowlet's own memory. The keys for the phone are made on your own devices.

## Notes in your own database

If you use the phone app away from home, Rowlet writes short notes into your own Firebase database: what it heard, did, and why it stayed quiet. Only Rowlet can write them, only Rowlet and your phone can read them. After one hour they are deleted. If a talk was not meant for Rowlet, the note says only "not for me", without the words.

## Electricity

12 volts and 5 volts are safe to touch, but a short circuit gets hot. Follow [the rules for building](03-build.md#safety-first), and never open the adapter.
