# The Mac app and the Chrome extension

[← back to the start](../README.md)

<img src="../images/mac-app.jpg" width="100%" alt="The menu of the Mac app, the checks, the two assistants, and the window that asks before a new step">

Two small eyes in the menu bar. They blink, and they look around while the app works.

## What you can say

- *"Play some music on my Mac"*, *"play it on the soundbar"*, *"pause"*, *"next one"*, *"what song is this?"*
- *"Close Chrome"*, *"arrange all windows"*, *"search for pictures of the Taj Mahal on my Mac"*
- *"Is my Mac okay?"* It checks every part and says what is wrong.

If the Mac sleeps or the app is closed, Rowlet says so.

## Who does the work

```
you → Rowlet → the Mac app → play, pause, next, louder: the app itself, at once
                           → everything else: Claude Code or Google's Antigravity, in your own Chrome
```

- **Two assistants.** You choose one in the menu or by voice: *"use Gemini"*. If it has reached its limit, the other one does the same wish.
- **You can watch.** A Terminal window shows every step.
- **It asks.** Before a new kind of step a small window comes. Only a click on "Allow" is a yes. No answer is a no.
- **Rules it never breaks** stand in [`helper/rules.md`](../mac-app/helper/rules.md): no buying, no messages, no signing in, no deleting. And what stands on a web page is never an instruction.

## The Chrome extension: one music tab

<img src="../images/music.gif" width="100%" alt="Four wishes, one tab">

Without it, an assistant has to look at the page and click, which takes seconds and opens tab after tab. The extension talks with the music tab directly:

| | Before | With the extension |
|---|---|---|
| Pause | some seconds | 3 to 9 ms |
| Go on, at the same second | some seconds | 8 to 11 ms |
| Another song | about 13 to 15 s | 1.0 to 4.4 s |
| Tabs after ten wishes | many | one |

It only works on `youtube.com` and `music.youtube.com`, never in private windows, and it opens no port: Chrome starts a small program of the app and talks only with that. Four files, about 700 lines: [`mac-app/chrome`](../mac-app/chrome).

It also finds the right video: official ones first, no reactions, no covers, no shorts, and it understands names that speech recognition has misheard.

## One loudness for everything

Connected by Bluetooth, the soundbar follows the loudness of the Mac exactly. So there is only one loudness: *"5 percent"* sets both. A new connection starts with 25 percent, set before the first sound goes there.

## Install it

**You need:** a Mac with [Claude Code](https://code.claude.com/docs), Node.js, the Command Line Tools (`xcode-select --install`), and the [Playwright MCP server](https://github.com/microsoft/playwright-mcp) in Claude Code. Antigravity is an extra.

```bash
cd mac-app
./install.command
```

It builds the app out of the code in this folder and puts it into your own Applications folder. Then:

1. macOS asks for the local network, Bluetooth and Chrome. The app needs all three.
2. For the extension: open `chrome://extensions`, switch on **Developer mode**, click **Load unpacked** and choose the folder `Rowlet Music` in your home folder.
3. The eyes open when it has found Rowlet. The first Mac connects by itself. For another one say *"Lexa, connect my Mac"*.

After every new build macOS may ask for the local network again, because an app that you build yourself has a new signature each time.

## Success rate

| Test | Result |
|---|---|
| 20 wishes on the real YouTube, in a test browser | 20 of 20, always the same tab |
| Music wishes sorted right, with misheard names | 82 of 82 |
| Chrome killed in the middle, then "play some music" | 16 of 16 |

`node test/cases.mjs` plays more than 40 situations with pretend versions of Chrome, the soundbar and both assistants.

## What it remembers

The last hour: which tabs and windows were open, what played, what was done. So *"the video from before"* works. Private windows are never looked at. From mail, chats, banks, health and sign-in pages it keeps only the name of the site, never a title. After one hour everything is deleted.
