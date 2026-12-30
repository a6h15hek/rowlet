// Tries Gemini with the real browser, silently: only pages without sound, no video. It uses the same adapter as the Rowlet app (helper/gemini.mjs).
// Nothing is answered here: if Google's app asks "may I?", nobody says yes, and the step does not happen.
//   node test/gemini-real.mjs [MODEL]          the result goes into gemini.log
import { spawn } from 'node:child_process';
import { appendFileSync, mkdirSync, writeFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { homedir } from 'node:os';
import { join } from 'node:path';
import { find, limit, chosen } from '../helper/google.mjs';
const PLACE = join(homedir(), 'Library/Caches/Rowlet/probe'), OUT = new URL('../gemini.log', import.meta.url).pathname, agy = find(''), T0 = Date.now(); mkdirSync(PLACE, { recursive: true }); writeFileSync(OUT, '');
const log = (s) => { s = `${((Date.now() - T0) / 1000).toFixed(1).padStart(6)}  ${s}`.replace(/[\w.+-]+@[\w-]+\.[\w.]+\b/g, (x) => /playwright/.test(x) ? x : '[account]').replace(/TOKEN=\S+/g, 'TOKEN=[key]'); appendFileSync(OUT, s + '\n'); console.log(s.slice(0, 220)); };
const mine = chosen(); log(`the person's own choice in Google's app: ${mine.toolPermission || 'asks'}${mine.agentMode ? ', ' + mine.agentMode : ''}`);
const p = spawn(process.execPath, [new URL('../helper/gemini.mjs', import.meta.url).pathname, agy, process.argv[2] || 'gemini-helium-low'], { cwd: PLACE, env: { ...process.env, ROWLET_DATA: PLACE }, stdio: ['pipe', 'pipe', 'pipe'] }); let done = () => {}, t0 = 0;
p.stderr.on('data', (d) => log('ERROR ' + String(d).trim().slice(0, 400))); p.on('close', (c) => { log(`ended (${c})`); done(null); });
const wish = (text) => new Promise((r) => { done = r; t0 = Date.now(); log('WISH  ' + text); p.stdin.write(JSON.stringify({ type: 'user', message: { role: 'user', content: [{ type: 'text', text }] } }) + '\n'); setTimeout(() => r(null), 120000); });
createInterface({ input: p.stdout }).on('line', (l) => {
  const m = JSON.parse(l), at = `+${((Date.now() - t0) / 1000).toFixed(1)}s`; if (m.type === 'system') log(`ready: ${m.model}, ${m.plan}, ${m.permissionMode}`);
  for (const c of m.message?.content || []) { if (c.type === 'tool_use') log(`  ${at} step   ${c.name} ${JSON.stringify(c.input).slice(0, 260)}`); if (c.type === 'text') log(`  ${at} says   ${c.text.slice(0, 600)}`); if (c.type === 'tool_result') log(`  ${at} ${c.is_error ? 'FAILED' : 'got   '} ${JSON.stringify(c.content.map((x) => x.text).join(' ')).slice(0, 420)}`); }
  if (m.type === 'result') { log(`  ${at} end    ${m.is_error ? 'NOT DONE: ' + m.result : 'done'}`); done(m); }
});
const q = await limit(agy); log(q ? `${Math.round(q.left * 100)} percent of the limit is left, until ${q.until.toLocaleString()}` : 'the limit is not known');
await wish('Open https://example.com in the browser and tell me the headline of the page.');
await wish('Search YouTube for "lofi beats", but do NOT open or play any video. Only read the titles of the first five results and tell me the first one.');
await wish('Which site is open in the browser now? One short sentence.');
const e = await limit(agy); log(e ? `${Math.round(e.left * 1000) / 10} percent of the limit is left` : 'the limit is not known'); p.stdin.end(); setTimeout(() => process.exit(0), 4000);
