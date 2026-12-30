// Tries the helper on a real Mac, with the real Chrome and the real Claude, without Rowlet: Chrome closed, tab closed, no window ... It uses a session and a folder of its own.
//   node test/real.mjs            all steps        node test/real.mjs closed tab       only these
//   WORKER=gemini node test/real.mjs ...           the same with Gemini
//   MUTE=yes node test/real.mjs ...                without any sound: the Mac is muted, and afterwards it is as it was before
import { execFileSync, spawn } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as chrome from '../helper/chrome.mjs';
const HERE = dirname(fileURLToPath(import.meta.url)), D = '/tmp/rowlet-check', sleep = (ms) => new Promise((r) => setTimeout(r, ms)), t0 = Date.now(), log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1).padStart(6), ...a);
const osa = (s) => { try { return execFileSync('/usr/bin/osascript', ['-e', s], { timeout: 15000 }).toString().trim(); } catch (e) { return 'osascript: ' + String(e.message).split('\n')[1]; } };
rmSync(D, { recursive: true, force: true }); mkdirSync(D, { recursive: true });
if (process.env.MUTE) {                                                        // it looks again and again if it is still muted
  const was = osa('output muted of (get volume settings)') === 'true', n = osa('output volume of (get volume settings)'), quiet = () => osa('set volume with output muted'); quiet(); log(`the Mac is muted now. Before: ${n} percent${was ? ', muted' : ''}`); setInterval(() => { if (osa('output muted of (get volume settings)') !== 'true') { quiet(); log('LOOK: something had switched the sound on. It is muted again'); } }, 1500).unref();
  process.on('exit', () => { for (let i = 0; i < 3 && /^\d+$/.test(n); i++) osa(`set volume output volume ${n} ${was ? 'with' : 'without'} output muted`); console.log(`the loudness is as before: ${osa('output volume of (get volume settings)')} percent, muted: ${osa('output muted of (get volume settings)')}`); }); for (const s of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(s, () => process.exit(1));
}
let p, done = null; const theirs = ((await chrome.tabs()) || []).map((t) => t.url).filter((u) => /^https?:/.test(u) && !chrome.video(u));
const mine = process.env.WORKER ? { worker: process.env.WORKER, ...(process.env.MODEL ? { gemini_model: process.env.MODEL } : {}) } : null;
async function helper(env = {}, config = mine) {
  if (config) writeFileSync(join(D, 'config.json'), JSON.stringify(config)); if (p) { const over = new Promise((r) => p.on('close', r)); p.stdin.end(); await Promise.race([over, sleep(4000)]); } p = spawn(process.execPath, [join(HERE, '../helper/helper.mjs')], { env: { ...process.env, ROWLET_DATA: D, ROWLET_LOG: join(D, 'session.log'), ROWLET_HOST: '127.0.0.1:9', ...env }, stdio: ['pipe', 'pipe', 'inherit'] });
  createInterface({ input: p.stdout }).on('line', (l) => { let m; try { m = JSON.parse(l); } catch { return; } if (m.ask) log('asks:', m.ask.what, m.ask.detail?.slice(0, 160)); if (m.check) for (const c of m.check) log('   ', c.good ? 'fine' : 'LOOK', c.name + ':', c.what); if (m.seconds !== undefined) done?.(m); });
}
await helper(); await sleep(300);
const wish = (text) => new Promise((r) => { const t = Date.now(); log('WISH', text); const late = setTimeout(() => done?.({ good: false, say: 'nothing came for 200 s' }), 200000); done = (m) => { done = null; clearTimeout(late); r({ ...m, s: ((Date.now() - t) / 1000).toFixed(1) }); }; p.stdin.write(JSON.stringify({ do: 'task', text }) + '\n'); });
const show = async () => { for (const t of (await chrome.tabs()) || [{ title: 'no answer from Chrome' }]) log('   tab', t.active ? '*' : ' ', t.loading ? 'loading' : '', (t.url || '').slice(0, 60), '|', (t.title || '').slice(0, 60)); };
const quit = async () => { osa('if application "Google Chrome" is running then tell application "Google Chrome" to quit'); for (let i = 0; i < 40 && await chrome.running(); i++) await sleep(250); log('Chrome is closed:', !(await chrome.running())); };
const page = (w) => wish(`Open this page with browser_navigate, exactly once, do nothing else, and then write only SAY: https://www.youtube.com/results?search_query=${w}`);
async function pages(config) {
  await helper({}, config); rmSync(join(D, 'session.json'), { force: true }); const r = []; const go = async (what, w) => { const m = await page(w); r.push(`${what} ${m.good ? m.s + ' s' : 'FAILED ' + m.s + ' s'}`); log('  ', r[r.length - 1]); };
  await quit(); await sleep(4000); await go('fresh Chrome', 'kesariya'); try { console.log(execFileSync('/bin/sh', ['-c', "ps -axo command | grep -i 'playwright' | grep -v grep | grep -o '[^ ]*_npx/[^ ]*' | sort | uniq -c; for f in $(ps -axo command | grep -o '/[^ ]*_npx/[^/]*' | sort -u); do echo $f $(grep '\"version\"' $f/node_modules/@playwright/mcp/package.json); done"]).toString()); } catch {}
  log('   50 seconds of rest'); await sleep(50000); await go('after a rest', 'arijit+singh'); await quit(); await sleep(4000); await go('fresh Chrome again', 'tum+hi+ho'); return { good: r.every((x) => !/FAILED/.test(x)), s: '-', say: r.join(', ') };
}
const STEPS = {
  closed: async () => { await quit(); await sleep(1500); return wish('play some music'); },
  again: () => wish('play Kesariya'),
  pause: () => wish('pause the music'),
  on: () => wish('go on with the music'),
  tab: async () => { for (const t of ((await chrome.tabs()) || []).filter((t) => chrome.video(t.url)).reverse()) await chrome.close(t); log('the tab with the music is closed'); await sleep(1000); return wish('play some lofi music'); },
  window: async () => { osa('tell application "Google Chrome" to close every window'); await sleep(1500); log('no window, Chrome runs:', await chrome.running()); return wish('play some music'); },
  closed2: async () => { await quit(); await sleep(800); return wish('play an old Kishore Kumar song'); },
  stop: () => wish('stop the music'),
  next: () => wish('next song'),
  forward: () => wish('go forward 30 seconds'),
  site: () => wish('open Wikipedia, look for the barn owl and tell me how long it gets'),
  what: () => wish('what is playing right now?'),
  app: async () => { const m = await wish('open the calculator'); await sleep(1500); log('the calculator runs:', osa('application "Calculator" is running')); osa('tell application "Calculator" to quit'); return m; },
  shut: async () => { const m = await wish('close Chrome'); await sleep(1500); log('Chrome runs:', await chrome.running()); return { ...m, good: m.good && !(await chrome.running()) }; },
  // the other one takes over in the middle of a song: pause and go on still work, although its browser tool cannot reach the old tab
  change: async () => { const other = mine?.worker === 'gemini' ? 'claude' : 'gemini'; await wish('play Senorita'); p.stdin.write(JSON.stringify({ do: 'worker', name: other }) + '\n'); await sleep(3000); await show(); const a = await wish('pause the music'); await sleep(1000); await show(); const b = await wish('go on'); await sleep(4000); await show(); const c = await wish('next song'); return { good: a.good && b.good && c.good, s: `${a.s} + ${b.s} + ${c.s}`, say: [a.say, b.say, c.say].join(' | ') }; },
  nowait: async () => { await helper({ ROWLET_SKIP: 'ready' }); await quit(); await sleep(1500); return wish('play Tum Hi Ho'); },      // as it was before: Claude's browser tool starts Chrome itself. Does the watchman get it going?
  two: async () => { const first = wish('play Senorita'); await sleep(5000); const second = wish('play Channa Mereya'); return second; },
  pack: async () => { await helper({}, { pack_at: 1000, pack_after: 3000 }); await wish('play some music'); log('now the session makes its memory smaller'); await sleep(45000); return wish('next song'); },
  // the bug of the browser tool: a fresh Chrome, then a page that nobody used for 50 seconds, then a fresh Chrome again. good: with the version from before the bug. bad: with the newest one
  // Chrome killed the hard way again and again, both versions in turns: how often does YouTube freeze?
  hard: async () => {
    const n = { good: [], bad: [] }; for (let i = 0; i < (+process.env.ROUNDS || 6); i++) for (const v of i % 2 ? ['bad', 'good'] : ['good', 'bad']) { await helper({ ROWLET_FAST: '2' }, { model: 'haiku', ...(v === 'bad' ? { browser_tool_before: '' } : {}) }); rmSync(join(D, 'session.json'), { force: true }); for (let k = 0; k < 2; k++) { try { execFileSync('/usr/bin/pkill', ['-9', '-x', 'Google Chrome']); } catch {} await sleep(3000); } const m = await page(['kishore+kumar', 'shreya+ghoshal', 'atif+aslam', 'kesariya', 'tum+hi+ho', 'arijit+singh'][i % 6]), slow = +m.s > 14 || !m.good; n[v].push(slow ? `FROZEN(${m.s})` : m.s); log(`   ${v === 'good' ? 'version without the bug' : 'newest version        '}: ${slow ? 'FROZEN, ' : ''}${m.s} s`); }
    return { good: !n.good.some((x) => /FROZEN/.test(x)), s: '-', say: `without the bug: ${n.good.join(' ')} | newest: ${n.bad.join(' ')}` };
  },
  // like a person does it: a video plays, Chrome is killed, and the same session has to open the next page. One session for all rounds
  real: async () => {
    const n = {}; for (const v of (process.env.VERSIONS || 'bad good').split(' ')) { n[v] = []; await helper({ ROWLET_FAST: '2' }, { model: 'haiku', ...(v === 'bad' ? { browser_tool_before: '' } : {}) }); rmSync(join(D, 'session.json'), { force: true }); log(v === 'good' ? 'the version without the bug:' : 'the newest version:');
      for (let i = 0; i < (+process.env.ROUNDS || 8); i++) { await wish(`Open this page with browser_navigate, exactly once, do nothing else, and then write only SAY: https://www.youtube.com/watch?v=${['l3Q_zHd3kCA', 'BddP6PYo2gs', 'DKEXeoKb1CQ', 'kXHiIxx2atA'][i % 4]}`); await sleep(2500 + 1500 * (i % 3)); try { execFileSync('/usr/bin/pkill', [...(i % 2 ? [] : ['-9']), '-x', 'Google Chrome']); } catch {} await sleep(2500); const m = await page(['kishore+kumar', 'shreya+ghoshal', 'atif+aslam', 'kesariya'][i % 4]), frozen = +m.s > 14 || !m.good; n[v].push(frozen ? `FROZEN(${m.s})` : m.s); log(`   round ${i + 1}: ${frozen ? 'FROZEN, ' : ''}${m.s} s`); } }
    return { good: !(n.good || []).some((x) => /FROZEN/.test(x)), s: '-', say: Object.entries(n).map(([v, l]) => `${v}: ${l.join(' ')}`).join(' | ') };
  },
  good: () => pages({ model: 'haiku' }), bad: () => pages({ model: 'haiku', browser_tool_before: '' }),
  // how long does a song take, with each model in turns? MODELS="gemini-helium-low gemini-4-hydrogen-low" ROUNDS=3
  speed: async () => {
    const n = {}, songs = ['Kesariya', 'Channa Mereya', 'Tum Hi Ho', 'Senorita', 'Shape of You', 'Raabta', 'Perfect by Ed Sheeran', 'Apna Bana Le', 'Agar Tum Saath Ho']; let k = 0;
    for (let i = 0; i < (+process.env.ROUNDS || 2); i++) for (const m of (process.env.MODELS || 'gemini-helium-low gemini-4-hydrogen-low sonnet').split(' ')) { await helper({}, /^gemini/.test(m) ? { worker: 'gemini', gemini_model: m } : { worker: 'claude', model: m }); n[m] ??= []; await wish('What is two plus two? Say only the number.'); for (let j = 0; j < 2; j++) { const r = await wish(`play ${songs[k++ % songs.length]}`); n[m].push(r.good ? +r.s : NaN); await sleep(2500); } }
    return { good: true, s: '-', say: Object.entries(n).map(([m, l]) => `${m}: ${l.join(' ')} (middle ${[...l].sort((a, b) => a - b)[Math.floor(l.length / 2)]} s)`).join(' | ') };
  },
  check: async () => { p.stdin.write(JSON.stringify({ do: 'check' }) + '\n'); await sleep(6000); return { good: true, s: '6' }; },
};
for (const n of process.argv.slice(2).length ? process.argv.slice(2) : Object.keys(STEPS)) { log(`--- ${n}`); const m = await STEPS[n](); log(`RESULT ${n}: ${m.good ? 'good' : 'NOT GOOD'} after ${m.s} s ${m.say || ''}`); await sleep(2500); let k = ''; try { k = readFileSync(join(D, 'plays.txt'), 'utf8').trim().replace('\n', ': '); } catch {} log('    it knows:', k); await show(); }
p.stdin.end(); const now_ = ((await chrome.tabs()) || []).map((t) => t.url); for (const u of new Set([...theirs, ...(process.env.REOPEN || '').split(' ').filter(Boolean)])) if (!now_.includes(u)) { log('opens a tab again that the test has closed:', u.slice(0, 60)); await chrome.open(u); await sleep(500); } await sleep(800); log('the notes of the helper:'); console.log(execFileSync('/bin/cat', [join(D, 'session.log')]).toString().replace(/\x1b\[[0-9;]*m/g, '')); process.exit(0);
