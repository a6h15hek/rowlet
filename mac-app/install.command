#!/bin/sh
# Builds Rowlet.app out of the code in this folder and puts it into your own Applications folder. Run it again after every change.
cd "$(dirname "$0")" || exit 1
say() { printf '\033[1;36m%s\033[0m\n' "$1"; }
stop() { printf '\033[1;31m%s\033[0m\n' "$1"; exit 1; }
find_() { for p in "/opt/homebrew/bin/$1" "/usr/local/bin/$1" "$HOME/.local/bin/$1" "$(command -v "$1" 2>/dev/null)"; do [ -x "$p" ] && { echo "$p"; return; }; done; }
node=$(find_ node); claude=$(find_ claude); app="$HOME/Applications/Rowlet.app"; data="$HOME/Library/Application Support/Rowlet"
[ -n "$node" ] || stop "Node.js is missing: install it first, for example with: brew install node"
[ -n "$claude" ] || stop "Claude Code is missing: https://code.claude.com/docs"
command -v swiftc >/dev/null || stop "The Command Line Tools are missing: run xcode-select --install"

say "1. building the app"
new="build/Rowlet.app/Contents"; mkdir -p "$new/MacOS" "$new/Resources/helper" "$new/Resources/chrome" build/old
swiftc -O -swift-version 5 -target "$(uname -m)-apple-macos13.0" app/main.swift app/Rowlet.swift app/Speaker.swift -o "$new/MacOS/Rowlet" || stop "it could not be built"
cp app/Info.plist "$new/Info.plist"; cp app/Rowlet.icns "$new/Resources/Rowlet.icns"; cp helper/*.mjs helper/rules.md helper/rowlet-native-host "$new/Resources/helper/"
chmod +x "$new/Resources/helper/rowlet-native-host"
cp chrome/manifest.json chrome/background.js chrome/content.js chrome/extension-id.txt "$new/Resources/chrome/"
codesign --force --sign - build/Rowlet.app 2>/dev/null || stop "it could not be signed"

say "2. settings"
mkdir -p "$data" "$HOME/Applications"; chmod 700 "$data"
"$node" -e '
const fs = require("fs"), [file, node, claude, rowlet] = process.argv.slice(1); let c = {}; try { c = JSON.parse(fs.readFileSync(file, "utf8")); } catch {} if (c.idle_minutes === 45) delete c.idle_minutes;      // the old value: now the session stays awake (0), so that it answers at once
fs.writeFileSync(file, JSON.stringify({ rowlet: "rowlet.local:8080", model: "sonnet", effort: "low", idle_minutes: 0, theatre_start: 25, ...c, node, claude, ...(rowlet ? { rowlet } : {}) }, null, 2) + "\n", { mode: 0o600 });
' "$data/config.json" "$node" "$claude" "$1"

say "3. the browser tool"      # the newest versions have a bug that freezes YouTube after Chrome was closed (see good_tool in helper/helper.mjs). So the session gets the last one without it, from a store of its own
before=$("$node" -e 'const c = JSON.parse(require("fs").readFileSync(process.argv[1], "utf8")); console.log(c.browser_tool_before ?? "2026-10-15")' "$data/config.json")
[ -n "$before" ] && npm_config_before="$before" npm_config_cache="$HOME/Library/Caches/Rowlet/npm" npm_config_yes=true PATH="$(dirname "$node"):$PATH" npx @playwright/mcp@latest --version </dev/null 2>/dev/null

agy=$(find_ agy)
if [ -z "$agy" ]; then say "   Gemini as a second worker is not set up. If you want it: brew install --cask antigravity-cli, then agy login, then run gemini-browser.command and this file again"
elif ! grep -q '"playwright"' "$HOME/.gemini/config/mcp_config.json" 2>/dev/null; then "$agy" mcp add playwright -- npx -y @playwright/mcp@0.0.83 --extension >/dev/null 2>&1; say "   Gemini has the browser tool now. Run gemini-browser.command once, so that Chrome does not ask each time"; fi

say "4. into your Applications folder"
pkill -x Rowlet && sleep 1
[ -d "$app" ] && mv "$app" "build/old/Rowlet-$(date +%Y%m%d-%H%M%S).app"
ditto build/Rowlet.app "$app" || stop "it could not be copied"
ext_id="$(tr -d '[:space:]' < "$app/Contents/Resources/chrome/extension-id.txt")"
mkdir -p "$HOME/Rowlet Music" && cp chrome/manifest.json chrome/background.js chrome/content.js chrome/extension-id.txt "$HOME/Rowlet Music/"      # Chrome cannot look into an app, so the extension lies in a normal folder too
[ -n "$ext_id" ] || stop "chrome/extension-id.txt is missing or empty"
nm_dir="$HOME/Library/Application Support/Google/Chrome/NativeMessagingHosts"
mkdir -p "$nm_dir"
"$node" -e '
const fs = require("fs"), [out, hostPath, extId] = process.argv.slice(1);
fs.writeFileSync(out, JSON.stringify({ name: "local.rowlet.music", description: "Rowlet Music tab bridge", path: hostPath, type: "stdio", allowed_origins: [`chrome-extension://${extId}/`] }, null, 2) + "\n", { mode: 0o644 });
' "$nm_dir/local.rowlet.music.json" "$app/Contents/Resources/helper/rowlet-native-host" "$ext_id"
open "$app" && say "Rowlet runs now: look for the two small eyes at the top right of the screen."
