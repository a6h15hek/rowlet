// Tests the real Rowlet Music Chrome extension against real YouTube in an isolated Chrome for Testing profile.
// Always runs with --mute-audio and NEVER touches the owner's Chrome, profile, devices, or running Rowlet app.
import { spawn } from 'node:child_process';
import { chmodSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, '..');
const CHROME = join(ROOT, 'tools/chrome-mac-arm64/Google Chrome for Testing.app/Contents/MacOS/Google Chrome for Testing');
const EXT_DIR = join(ROOT, 'chrome');
const EXT_ID = readFileSync(join(EXT_DIR, 'extension-id.txt'), 'utf8').trim();
const PROFILE = join(ROOT, 'tools/test-profile');
const DATA = '/tmp/rowlet-ext-real';
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

if (!existsSync(CHROME)) { console.error('Chrome for Testing missing at', CHROME); process.exit(1); }

rmSync(DATA, { recursive: true, force: true });
mkdirSync(DATA, { recursive: true, mode: 0o700 });
rmSync(PROFILE, { recursive: true, force: true });
mkdirSync(join(PROFILE, 'NativeMessagingHosts'), { recursive: true });

// Wrapper passes ROWLET_DATA=/tmp/rowlet-ext-real to the real native host without touching system paths.
const wrapper = join(DATA, 'rowlet-native-host-test');
writeFileSync(wrapper, `#!/bin/sh\nexport ROWLET_DATA="${DATA}"\nexport ROWLET_NODE="/opt/homebrew/bin/node"\nexec "${join(ROOT, 'helper/rowlet-native-host')}"\n`, { mode: 0o755 });
chmodSync(wrapper, 0o755);

writeFileSync(join(PROFILE, 'NativeMessagingHosts/local.rowlet.music.json'), JSON.stringify({
  name: 'local.rowlet.music',
  description: 'Rowlet Music isolated test host',
  path: wrapper,
  type: 'stdio',
  allowed_origins: [`chrome-extension://${EXT_ID}/`],
}, null, 2) + '\n');

// No-op osascript stub so helper NEVER touches the owner's real Google Chrome or volume.
const stubOsa = join(DATA, 'stub-osa');
writeFileSync(stubOsa, '#!/bin/sh\nif [ "$1" = running ]; then exit 1; fi\ncase "$2" in *"output volume of"*) echo 50;; *"repeat with w in windows"*) echo closed;; esac\nexit 0\n', { mode: 0o755 });
const stubOpen = join(DATA, 'stub-open');
writeFileSync(stubOpen, '#!/bin/sh\nexit 0\n', { mode: 0o755 });

let extOnline = false;
const answers = [];
const helper = spawn('/opt/homebrew/bin/node', [join(ROOT, 'helper/helper.mjs')], {
  env: {
    ...process.env,
    ROWLET_DATA: DATA,
    ROWLET_LOG: join(DATA, 'session.log'),
    ROWLET_HOST: '127.0.0.1:9',
    ROWLET_OSASCRIPT: stubOsa,
    ROWLET_OPEN: stubOpen,
    ROWLET_CLAUDE: join(HERE, 'fake-claude.mjs'),
    ROWLET_GEMINI: '',
  },
  stdio: ['pipe', 'pipe', 'inherit'],
});
createInterface({ input: helper.stdout }).on('line', (l) => {
  try {
    const m = JSON.parse(l);
    if (typeof m.ext === 'boolean') extOnline = m.ext;
    if (m.ms !== undefined || m.seconds !== undefined) answers.push(m);
  } catch {}
});

const chrome = spawn(CHROME, [
  `--user-data-dir=${PROFILE}`,
  `--load-extension=${EXT_DIR}`,
  `--disable-extensions-except=${EXT_DIR}`,
  '--mute-audio',
  '--autoplay-policy=no-user-gesture-required',
  '--no-first-run',
  '--no-default-browser-check',
  '--disable-sync',
  '--window-size=1100,760',
  'about:blank',
], { stdio: ['ignore', 'ignore', 'pipe'] });

let chromeErr = '';
chrome.stderr.on('data', (d) => { chromeErr += String(d).slice(-400); });

// Wait up to 20s for extension to connect via native messaging.
const tWait = Date.now();
while (!extOnline && Date.now() - tWait < 20000) await sleep(200);
console.log(`Extension connected: ${extOnline} (${((Date.now() - tWait) / 1000).toFixed(1)} s)`);
if (!extOnline) {
  console.error('Native messaging did not connect.\nHelper log:', readFileSync(join(DATA, 'session.log'), 'utf8').replace(/\x1b\[[0-9;]*m/g, ''));
  console.error('Chrome stderr tail:', chromeErr.slice(-500));
  chrome.kill('SIGTERM'); helper.stdin.end(); process.exit(1);
}

// Helper to inspect YouTube tab count directly via music.sock isn't exposed externally, so we check via `context.json` + helper log + direct `state`.
const sendWish = async (text, waitMs = 15000) => {
  const before = answers.length;
  const t0 = Date.now();
  helper.stdin.write(JSON.stringify({ do: 'task', text }) + '\n');
  while (answers.length <= before && Date.now() - t0 < waitMs) await sleep(30);
  const dt = Date.now() - t0;
  const ans = answers[before] || { good: false, say: 'TIMEOUT', did: '' };
  return { text, dt, ...ans };
};

// 20 consecutive varied wishes against real YouTube.
const WISHES = [
  { w: 'play Kesariya by Arijit Singh', kind: 'song' },
  { w: 'what is playing?', kind: 'status' },
  { w: 'pause the music', kind: 'fast' },
  { w: 'play the music', kind: 'fast' },
  { w: 'play it on the home theatre', kind: 'fast' },
  { w: 'go forward 30 seconds', kind: 'fast' },
  { w: 'pause', kind: 'fast' },
  { w: 'go on', kind: 'fast' },
  { w: 'play Romantic Hits By Jubin Nautiyal', kind: 'song' },
  { w: 'pause the music', kind: 'fast' },
  { w: 'continue', kind: 'fast' },
  { w: 'play songs by jubin nautial', kind: 'song' },
  { w: 'next song', kind: 'next' },
  { w: 'play from the middle', kind: 'fast' },
  { w: 'close the music', kind: 'close' },
  { w: 'start it again', kind: 'song' },
  { w: 'pause', kind: 'fast' },
  { w: 'play Señorita', kind: 'song' },
  { w: 'pause', kind: 'fast' },
  { w: 'play Zingaat', kind: 'song' },
];

const cleanup = () => {
  try { helper.stdin.end(); } catch {}
  try { helper.kill('SIGTERM'); } catch {}
  try { chrome.kill('SIGTERM'); } catch {}
};
process.on('exit', cleanup);
process.on('SIGINT', () => { cleanup(); process.exit(1); });
process.on('SIGTERM', () => { cleanup(); process.exit(1); });

const results = [];
let failures = 0;
for (let i = 0; i < WISHES.length; i++) {
  const { w, kind } = WISHES[i];
  // Small natural pause so YouTube finishes rendering before rapid follow-up wishes.
  if (i > 0 && ['play from the middle', 'pause the music', 'pause', 'next song'].includes(w)) await sleep(1200);
  const r = await sendWish(w, 20000);
  const overFast = kind === 'fast' && r.dt > 500;
  const overSong = kind === 'song' && r.dt > 5000;
  const ok = !!r.good && !overFast && !overSong;
  if (!ok) failures++;
  results.push({ i: i + 1, w, kind, dt: r.dt, good: !!r.good, did: r.did || r.say || '', ok });
  console.log(`${String(i + 1).padStart(2)}. ${ok ? 'OK  ' : 'FAIL'} ${String(r.dt).padStart(5)} ms  [${kind.padEnd(6)}] ${w}  -> ${r.did || r.say || ''}`);
}

const logText = readFileSync(join(DATA, 'session.log'), 'utf8').replace(/\x1b\[[0-9;]*m/g, '');
const ctx = (() => { try { return JSON.parse(readFileSync(join(DATA, 'context.json'), 'utf8')); } catch { return null; } })();
console.log('\nContext last_music:', JSON.stringify(ctx?.last_music));
console.log(`Summary: ${results.length - failures}/${results.length} passed`);
const fastMax = Math.max(...results.filter((x) => x.kind === 'fast').map((x) => x.dt));
const songMax = Math.max(...results.filter((x) => x.kind === 'song').map((x) => x.dt));
console.log(`Max fast: ${fastMax} ms | Max song: ${songMax} ms`);
if (failures) console.log('\n--- Helper log ---\n' + logText);

helper.stdin.end();
await sleep(300);
chrome.kill('SIGTERM');
await sleep(500);
process.exit(failures ? 1 : 0);
