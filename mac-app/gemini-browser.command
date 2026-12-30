#!/bin/bash
# Gives Gemini the same browser as Claude: your Chrome, through the Playwright extension.
# You paste the key of the extension yourself. It goes straight into Google's own settings and is shown nowhere.
export PATH="$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"; clear
printf 'Gemini gets your Chrome, the same way as Claude.\n\n1. In Chrome, on the page "Playwright Extension", find the box "Token" and click the copy sign.\n   (The page is behind the puzzle piece at the top right of Chrome.)\n2. Click into this window, press Cmd+V once, then Enter. Instead of the key you see dots.\n'
while :; do
  printf '\nKey: '; K=''; stty -echo; while IFS= read -rn1 c; do [ -z "$c" ] && break; K+="$c"; printf '.'; done; stty echo; echo
  K="${K//$'\e[200~'/}"; K="${K//$'\e[201~'/}"; K="$(printf %s "$K" | tr -d '[:space:]"')"; K="${K##*TOKEN=}"      # the whole line or only the key: both are fine
  [ ${#K} -eq 86 ] && [ "${K:0:43}" = "${K:43}" ] && K="${K:0:43}"                                                   # pasted two times: also fine
  [[ "$K" =~ ^[A-Za-z0-9_-]{43}$ ]] && break; echo "That is not the key (it has 43 letters, this has ${#K}). Please copy it again and paste it once more."
done
if agy mcp add --env PLAYWRIGHT_MCP_EXTENSION_TOKEN="$K" playwright -- npx -y @playwright/mcp@0.0.83 --extension >/dev/null 2>&1; then echo "Done. Gemini can use your Chrome now, without a question each time."; else echo "It did not work. Is Google's app installed? Try: agy --version"; fi
unset K; echo; echo "You can close this window."
