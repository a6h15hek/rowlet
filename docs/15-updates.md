# Updates over the internet

[← back to the start](../README.md)

A new program reaches Rowlet from anywhere, but it never installs itself.

1. You sign the program on your computer and put it into your own Firebase database, in pieces.
2. Rowlet sees it within a minute. The phone app shows what is new.
3. You tap **Install** (with your fingerprint), or you say *"Lexa, update yourself"* and then *"yes"*.
4. Rowlet loads it, checks it twice and starts again.
5. **Three minutes to prove itself:** Wi-Fi, microphones, display and Google must work. Otherwise the old program comes back by itself, and the app shows why.

## What it refuses

| What | Result |
|---|---|
| signed with another key | refused before anything is loaded |
| one wrong or missing piece | refused, nothing is written |
| an older or the same version, or one that failed before | refused |
| a talk is going on | it waits until you are done |
| a timer rings, or ends within two minutes | refused |
| less than 80 kB of fast memory, or no internet | refused |
| the power goes off in the middle | the old program starts |

**Tested on a computer:** 1,000 updates stopped at random places, not one left Rowlet without a working program. A first update on the real device over the internet is still to come. Loading over the home Wi-Fi works every day.

## Set it up

You need your own Firebase project, as for [the phone app](10-phone-app.md#at-home-and-away), and its tool `firebase`.

```bash
cd tools/cloud
node update.mjs keygen                  # makes your key. The secret part stays in tools/secret, never give it away
```

Put the public key it shows into `firmware/components/rowlet/update_key.h`, build, and load this program once over your home Wi-Fi. As long as the key there is empty, Rowlet refuses every update.

For every new version: raise `ROWLET_VERSION` in the same file, build, then:

```bash
node update.mjs sign firmware.ota.bin --version 53 --note "what is new" --out new
node -e 'const f=require("fs"),n=f.readdirSync("new/pieces").length;f.writeFileSync("new/pieces.json",JSON.stringify(Array.from({length:n},(_,i)=>f.readFileSync("new/pieces/"+i+".b64","utf8"))))'
firebase database:set /devices/main/update/pieces new/pieces.json --project YOUR-PROJECT
firebase database:set /devices/main/update/meta new/meta.json --project YOUR-PROJECT      # last, so Rowlet never sees half of it
```

The database rules in [`android-app/firebase`](../android-app/firebase) allow only Rowlet to read the program and to delete it afterwards. Nobody but you, as the owner of the project, can put one there.

Tests: `tools/cloud/run.sh` and `python3 tools/bench/test_update_bench.py`.
