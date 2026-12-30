# The Mac app and the Chrome extension

```bash
./install.command
```

**The guide:** [what it does, how to install it, what it may do](../docs/09-mac-app.md)

| Folder | What is in it |
|---|---|
| `app/` | the eyes in the menu bar, the menu, the window that asks (Swift). Bluetooth and loudness are in `Speaker.swift` |
| `helper/` | the part that talks with Rowlet, plays music and gives wishes to Claude or Gemini (Node.js, no packages) |
| `chrome/` | the extension for the one music tab. `background.js` finds the tab, `content.js` plays and pauses |
| `test/` | pretend versions of Claude, Gemini, Chrome, the loudness and the soundbar |

```bash
node test/cases.mjs            # more than 40 situations, about 2 minutes
node test/music-wishes.mjs     # does it understand which music you want?
```

`gemini-browser.command` gives Google's Antigravity the same browser tool. You need it only if you want Gemini as second assistant.
