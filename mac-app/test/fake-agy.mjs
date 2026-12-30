#!/usr/bin/env node
// Behaves like Google's terminal app ("agy acp", "agy usage --json"): for trying the switch between Claude and Gemini without the real one. It asks before every step, like the real one does.
import { appendFileSync, readFileSync, writeFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
const D = process.env.ROWLET_DATA, get = (n) => { try { return readFileSync(`${D}/${n}`, 'utf8'); } catch { return ''; } }, full = () => /gemini/.test(get('full.txt')), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
if (process.argv[2] === '--version') { console.log('1.6.4'); process.exit(0); }
if (process.argv[2] === 'usage') { if (/gemini/.test(get('out.txt'))) process.exit(1); console.log(JSON.stringify({ command: { data: { groups: [{ name: 'Gemini Models', description: 'Models within this group: Gemini Helium, Gemini Hydrogen', buckets: [{ remaining_fraction: full() ? 0 : +get('left.txt') || 0.8, reset_time: new Date(Date.now() + 125 * 60000).toISOString(), window: '5h' }, { remaining_fraction: 0.97, reset_time: new Date(Date.now() + 9e8).toISOString(), window: 'weekly' }] }] } } })); process.exit(0); }
if (process.argv[2] !== 'acp') process.exit(2);
const send = (o) => process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...o }) + '\n'), wait = new Map(); let n = 0, k = 0, halt = null, sid = '';
const up = (update) => send({ method: 'session/update', params: { sessionId: sid, update } }), cut_by = (ms) => Promise.race([sleep(ms), new Promise((r) => { halt = () => r('cut'); })]).finally(() => { halt = null; });
const ask = (toolCall) => new Promise((r) => { const id = `q${++n}`; wait.set(id, r); send({ id, method: 'session/request_permission', params: { sessionId: sid, toolCall, options: [{ optionId: 'yes', kind: 'allow_once', name: 'Allow' }, { optionId: 'no', kind: 'reject_once', name: 'Deny' }] } }); });
const tab = (url, title, more = {}) => { const T = `${D}/tabs.txt`; let l = readFileSync(T, 'utf8').trim().split('\n'); if (l[0] !== 'open') l = ['open']; if (!more.behind) l = l.map((x) => x.replace(/^([^¦]*¦\d+)¦true/, '$1¦false')); l.push(`1¦${l.length}¦${!more.behind}¦${!!more.loading}¦${url}¦${title}`); writeFileSync(T, l.join('\n') + '\n'); };
const count = (f) => { const c = +get(f) || 0; writeFileSync(`${D}/${f}`, String(c + 1)); return c; };
/// one step. false: the person said no, or it was stopped
async function step(name, rawInput, reply, before) {
  const toolCallId = `c${++k}`, c = { toolCallId, name, rawInput, title: name }; if (!/gemini/.test(get('free_hand.txt'))) { const a = await ask(c); if (a.outcome?.optionId !== 'yes') { up({ sessionUpdate: 'tool_call', ...c, status: 'failed' }); return false; } }
  up({ sessionUpdate: 'tool_call', ...c, status: 'in_progress' }); if (before && await before() === 'cut') return false; await sleep(60); up({ sessionUpdate: 'tool_call_update', toolCallId, name, rawInput, status: 'completed', content: [{ content: { type: 'text', text: reply } }] }); return true;
}
const browse = (tool, args, reply, before) => step('call_mcp_tool', { ServerName: 'playwright', ToolName: tool, Arguments: args }, reply, before), say = (text) => { for (const x of text.match(/.{1,9}/gs) || []) up({ sessionUpdate: 'agent_message_chunk', content: { type: 'text', text: x } }); };
async function prompt(t) {
  appendFileSync(`${D}/asked-gemini.log`, JSON.stringify(t) + '\n'); up({ sessionUpdate: 'usage_update', used: /big/.test(t) ? 90000 : 12000 }); if (full()) throw { code: -32603, message: 'Internal error', data: 'the request could not be done' };
  if (t === '/compact') { await sleep(200); return; } if (/say nothing/.test(t) && !count('silent')) return await cut_by(600000);
  if (/\bhang\b/.test(t)) { const second = count('hung'); if (!(second && /once/.test(t))) { let c; await browse('browser_navigate', { url: 'https://www.youtube.com/watch?v=HANGING' }, 'ok', async () => { tab('about:blank', 'Loading https://www.youtube.com/watch', { loading: true, behind: true }); return c = await cut_by(600000); }); return c; } }
  const s = /play song (\w+)/.exec(t); if (s || /play .*(music|song)|\bhang\b/.test(t)) { const v = s?.[1] || 'anysong1'; if (/slow/.test(t) && await cut_by(4000)) return 'cut'; if (!await browse('browser_navigate', { url: `https://www.youtube.com/watch?v=${v}` }, `### Page\n- Page URL: https://www.youtube.com/watch?v=${v}`)) return; tab(`https://www.youtube.com/watch?v=${v}`, `${v} - YouTube`); await browse('browser_evaluate', { function: '() => 1' }, `### Result\n"plays ${v} - YouTube"`); return say('Done.\nSAY:'); }
  if (/next/.test(t)) { await browse('browser_press_key', { key: 'Shift+N' }, '### Result\n"plays Next One - YouTube"'); return say('SAY:'); }
  if (/photos/.test(t)) { if (await step('run_command', { CommandLine: 'open -a Photos', toolSummary: 'Opens Photos' }, '')) say('SAY: Photos is open.'); return; } say('SAY: done by Gemini');
}
createInterface({ input: process.stdin }).on('line', async (l) => {
  const m = JSON.parse(l), good = (result) => send({ id: m.id, result }); if (m.id !== undefined && !m.method) { const w = wait.get(m.id); wait.delete(m.id); return w?.(m.result); }
  if (m.method === 'initialize') return good({ protocolVersion: 1, agentCapabilities: { _meta: { antigravity: { systemPrompt: { append: true } } } } }); if (m.method === 'session/cancel') return halt?.(); if (m.method === 'session/set_model') appendFileSync(`${D}/models.log`, m.params.modelId + '\n');
  if (/^session\/(new|resume)$/.test(m.method)) { if (/gemini/.test(get('out.txt'))) return send({ id: m.id, error: { code: -32000, message: 'Authentication required' } }); if (m.method === 'session/resume' && m.params.sessionId === 'lost') return send({ id: m.id, error: { code: -32602, message: 'session not found' } }); sid = m.params.sessionId || 'g-' + process.pid; appendFileSync(`${D}/sessions.log`, `${m.method} ${sid}\n`); return good({ ...(m.method === 'session/new' ? { sessionId: sid } : {}), models: { currentModelId: 'gemini-helium-high', availableModels: ['helium', '4-hydrogen'].flatMap((f) => ['high', 'medium', 'low'].map((l) => ({ modelId: `gemini-${f}-${l}` }))) }, modes: { currentModeId: 'default', availableModes: [{ id: 'default' }, { id: 'auto' }] } }); }
  if (m.method === 'session/prompt') { try { const c = await prompt(m.params.prompt[0].text); good({ stopReason: c === 'cut' ? 'cancelled' : 'end_turn', usage: {} }); } catch (error) { send({ id: m.id, error: error.code ? error : { code: -32603, message: String(error) } }); } return; } good({});
}).on('close', () => process.exit(0));
