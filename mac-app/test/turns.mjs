// How long does each Gemini model think about one step? Without a browser, without sound, nothing is changed.
//   node test/turns.mjs gemini-4-hydrogen-medium gemini-helium-medium ...
import { spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { homedir } from 'node:os';
import { join } from 'node:path';
import { find, limits } from '../helper/google.mjs';
const PLACE = join(homedir(), 'Library/Caches/Rowlet/probe'), agy = find(''); mkdirSync(PLACE, { recursive: true }); const p = spawn(agy, ['acp'], { cwd: PLACE, stdio: ['pipe', 'pipe', 'ignore'] }), wait = new Map(); let n = 0, text = '';
const send = (o) => p.stdin.write(JSON.stringify({ jsonrpc: '2.0', ...o }) + '\n'), call = (method, params) => new Promise((r) => { const id = ++n; wait.set(id, r); send({ id, method, params }); });
createInterface({ input: p.stdout }).on('line', (l) => { const m = JSON.parse(l); if (m.method === 'session/request_permission') return send({ id: m.id, result: { outcome: { outcome: 'cancelled' } } }); if (m.method === 'session/update') { if (m.params.update.sessionUpdate === 'agent_message_chunk') text += m.params.update.content?.text || ''; return; } if (m.id !== undefined && !m.method) { wait.get(m.id)?.(m); wait.delete(m.id); } });
await call('initialize', { protocolVersion: 1, clientInfo: { name: 'rowlet', version: '1.0.0' }, clientCapabilities: {} }); const s = (await call('session/new', { cwd: PLACE, mcpServers: [], _meta: { antigravity: { systemPrompt: { append: 'Use no tools. Answer at once with one line.' } } } })).result.sessionId;
const Q = [['Which YouTube search address would you open for the wish "play some old Kishore Kumar songs"? Only the address.', /youtube\.com\/results/], ['Which of these fits "play Kesariya": A) Kesariya reaction video B) Kesariya official video C) Kesariya dance class? Only the letter.', /^\W*B/i], ['A train leaves at 9:40 and needs 95 minutes, then a bus takes 25 minutes after 10 minutes of waiting. When do I arrive? Only the time.', /11[:.]50/]];
const R = {}; for (let round = 0; round < 2; round++) for (const m of process.argv.slice(2)) { await call('session/set_model', { sessionId: s, modelId: m }); R[m] ??= { s: [], right: 0, used: 0 }; const a = (await limits(agy))?.[0]?.left ?? 0; for (const [q, good] of Q) { text = ''; const t = Date.now(); await call('session/prompt', { sessionId: s, prompt: [{ type: 'text', text: q }] }); R[m].s.push((Date.now() - t) / 1000); if (good.test(text.trim())) R[m].right++; } R[m].used += a - ((await limits(agy))?.[0]?.left ?? 0); }
for (const [m, r] of Object.entries(R)) { const l = [...r.s].sort((a, b) => a - b); console.log(m.padEnd(28), 'middle', l[l.length >> 1].toFixed(1), 's | each', r.s.map((x) => x.toFixed(1)).join(' '), '| right', r.right, 'of', r.s.length, '| used', (r.used * 100).toFixed(2), 'percent of the 5 hours'); } p.stdin.end(); setTimeout(() => process.exit(0), 1500);
