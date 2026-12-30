// Gemini as the second worker: runs Google's terminal app (Antigravity CLI, "agy acp") and speaks with the helper in the same lines as Claude Code does.
// So the helper does not care who works: the same wishes go in, the same steps and answers come out.
// Before every action Google's app asks "may I?". Unless the person has allowed more on Google's own screen (agy, then /config), the question goes to the same window as Claude's questions. Nothing is answered here without the person.
//   node gemini.mjs AGY-PROGRAM MODEL [SESSION]        started by helper.mjs
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { chosen, limit } from './google.mjs';
import { person } from './person.mjs';
import { seen } from './seen.mjs';
const [agy, model, old] = process.argv.slice(2), out = (o) => process.stdout.write(JSON.stringify(o) + '\n');
const RULES = readFileSync(join(dirname(fileURLToPath(import.meta.url)), 'rules.md'), 'utf8') + `
YOUR BROWSER TOOLS are on the server "playwright". Call them at once with call_mcp_tool, you know their form already, so do not read their description files: {"ServerName": "playwright", "ToolName": "browser_navigate", "Arguments": {"url": "..."}}, browser_evaluate with {"function": "() => ..."}, browser_press_key with {"key": "k"}, browser_snapshot with {}, browser_click with {"element": "what it is", "target": "its ref from the snapshot"}.
Do not make plans, lists or files for a wish, and use no other agents. If the person refuses a step, stop and say so in the SAY line.`;
const p = spawn(agy, ['acp'], { stdio: ['pipe', 'pipe', 'pipe'] }), wait = new Map(); let n = 0, session = '', text = '', used = 0, busy = false, cut = false, no = false, last = '', begun = false, all = [], uses = '', want = model; const steps = new Set(), lines = [];
const send = (o) => { try { p.stdin.write(JSON.stringify({ jsonrpc: '2.0', ...o }) + '\n'); } catch {} };
const call = (method, params) => new Promise((good, bad) => { const id = ++n; wait.set(id, { good, bad }); send({ id, method, params }); });
p.on('error', (e) => { process.stderr.write(e.code === 'ENOENT' ? 'Google\'s terminal app (agy) was not found on this Mac' : e.message); process.exit(1); }); p.stdin.on('error', () => {}); p.stderr.on('data', (d) => { last = String(d).trim().split('\n').pop(); });
p.on('close', (c) => { if (busy) end_turn(true, last || `Google's terminal app ended (${c})`); process.stderr.write(last || ''); process.exit(c || 0); });

/// Google's names for the steps, in the words that the helper and the window know from Claude
function named(c) {
  const a = c.rawInput || c.args || {}, k = c.name || ''; if (k === 'call_mcp_tool') return [`mcp__${a.ServerName}__${a.ToolName}`, a.Arguments || {}]; const path = a.Path || a.TargetFile || a.AbsolutePath || a.path || '';
  if (k === 'run_command') return ['Bash', { command: a.CommandLine || c.title || '', description: a.toolSummary || '' }]; if (k === 'search_web') return ['WebSearch', { query: a.query || a.Query || '' }]; if (k === 'read_url' || k === 'read_url_content') return ['WebFetch', { url: a.Url || a.url || '' }];
  if (k === 'read_file') return ['Read', { file_path: path }]; if (k === 'write_file') return ['Write', { file_path: path }]; if (k === 'edit_file') return ['Edit', { file_path: path }]; return [k || c.title || 'something', a];
}
const words = (c) => (c.content || []).map((x) => x.content?.text || x.text || '').join('\n') || (typeof c.rawOutput === 'string' ? c.rawOutput : '');
function news(u) {
  if (!begun) return;                                                          // an old talk that is told again
  if (u.sessionUpdate === 'agent_message_chunk') { text += u.content?.text || ''; return; }
  if (u.sessionUpdate === 'usage_update') { used = u.used || used; return; }
  if (u.sessionUpdate !== 'tool_call' && u.sessionUpdate !== 'tool_call_update') return; const id = u.toolCallId;
  if (!steps.has(id) && (u.name || u.rawInput)) { steps.add(id); const [name, input] = named(u); out({ type: 'assistant', message: { usage: { input_tokens: used }, content: [{ type: 'tool_use', id, name, input }] } }); }
  if (u.status === 'completed' && /^mcp__playwright__/.test(named(u)[0])) try { seen(words(u)); } catch {}
  if (u.status === 'completed' || u.status === 'failed') out({ type: 'user', message: { content: [{ type: 'tool_result', tool_use_id: id, is_error: u.status === 'failed', content: [{ type: 'text', text: words(u).slice(0, 20000) }] }] }, tool: named(u)[0] });
}
async function may(q) {                                                        // the person decides, in the window of the Rowlet app
  const [name, input] = named(q.toolCall || {}), yes = await person(name, input), pick = (kind) => q.options?.find((o) => o.kind === kind)?.optionId; no ||= !yes; return { outcome: yes && pick('allow_once') ? { outcome: 'selected', optionId: pick('allow_once') } : pick('reject_once') ? { outcome: 'selected', optionId: pick('reject_once') } : { outcome: 'cancelled' } };
}
createInterface({ input: p.stdout }).on('line', async (l) => {
  let m; try { m = JSON.parse(l); } catch { return; } if (m.id !== undefined && !m.method) { const w = wait.get(m.id); wait.delete(m.id); return m.error ? w?.bad(m.error) : w?.good(m.result || {}); }
  if (m.method === 'session/update') return news(m.params?.update || {}); if (m.method === 'session/request_permission') return send({ id: m.id, result: await may(m.params || {}) }); if (m.id !== undefined) send({ id: m.id, error: { code: -32601, message: 'not possible here' } });
});

const clock = (d) => `${d.toLocaleString('en-US', { month: 'short' })} ${d.getDate()}, ${d.getHours() % 12 || 12}:${String(d.getMinutes()).padStart(2, '0')}${d.getHours() < 12 ? 'am' : 'pm'}`;
function end_turn(bad, s) { busy = false; if (text.trim()) out({ type: 'assistant', message: { usage: { input_tokens: used }, content: [{ type: 'text', text }] } }); out({ type: 'result', subtype: bad ? 'error' : 'success', is_error: !!bad, result: bad ? s : text }); text = ''; setImmediate(next); }
/// the wished model, or the nearest one that this account has
const fits = (m) => [m, m.replace(/-\w+$/, '-medium'), 'gemini-helium-medium', 'gemini-4-hydrogen-medium', uses].find((x) => x && all.includes(x)) || '';
async function next() {
  if (busy || !session || !lines.length) return; busy = true; cut = no = false; text = ''; const t = lines.shift(), m = fits(want);
  try { if (m && m !== uses) { await call('session/set_model', { sessionId: session, modelId: m }); uses = m; } const r = await call('session/prompt', { sessionId: session, prompt: [{ type: 'text', text: t }] }); used = r.usage?.totalTokens && !used ? r.usage.totalTokens : used; if (!cut && !/SAY:/.test(text) && /quota|rate limit|limit reached|exhausted/i.test(text)) throw new Error(text.trim());
    if (no && !text.trim()) text = 'SAY: You did not allow it.'; end_turn(cut || r.stopReason === 'cancelled', 'stopped'); }
  catch (e) { const s = [e.message, typeof e.data === 'string' ? e.data : e.data ? JSON.stringify(e.data) : ''].filter(Boolean).join(': '), q = await limit(agy); end_turn(true, q && q.left < 0.004 ? `You've hit your limit · resets ${clock(q.until)}` : /quota|exhaust|limit reached|too many requests/i.test(s) ? `Usage limit reached. ${s}` : s); }
}
createInterface({ input: process.stdin }).on('line', (l) => {
  let m; try { m = JSON.parse(l); } catch { return; } if (m.type === 'control_request') { if (busy) { cut = true; send({ method: 'session/cancel', params: { sessionId: session } }); } return; }
  if (m.type === 'model') { want = m.model; return; } const t = (m.message?.content || []).map((c) => c.text || '').join('\n'); if (t) { lines.push(t.startsWith('/compact') ? '/compact' : t); if (begun) next(); }
}).on('close', () => { p.stdin.end(); setTimeout(() => p.kill('SIGTERM'), 1500); });
for (const s of ['SIGINT', 'SIGTERM']) process.on(s, () => { p.kill(s); setTimeout(() => process.exit(0), 1500); });

try {
  const i = await call('initialize', { protocolVersion: 1, clientInfo: { name: 'rowlet', version: '1.0.0' }, clientCapabilities: { fs: { readTextFile: false, writeTextFile: false }, terminal: false } }), more = i.agentCapabilities?._meta?.antigravity?.systemPrompt?.append ? { _meta: { antigravity: { systemPrompt: { append: RULES } } } } : {}; let s = null;
  if (old) try { s = { ...(await call('session/resume', { sessionId: old, cwd: process.cwd(), mcpServers: [] })), sessionId: old }; } catch {} s ??= await call('session/new', { cwd: process.cwd(), mcpServers: [], ...more }); session = s.sessionId;
  all = (s.models?.availableModels || []).map((x) => x.modelId); uses = s.models?.currentModelId || ''; const best = fits(want); if (best && best !== uses) await call('session/set_model', { sessionId: session, modelId: best }).then(() => { uses = best; }, () => {});
  const mode = chosen().agentMode, now = s.modes?.currentModeId || 'default'; let is = now; if (mode && mode !== now && s.modes?.availableModes?.some((x) => x.id === mode)) await call('session/set_mode', { sessionId: session, modeId: mode }).then(() => { is = mode; }, () => {});      // the person's own choice on Google's screen counts here too
  out({ type: 'system', subtype: 'init', session_id: session, model: uses, permissionMode: chosen().toolPermission === 'always-proceed' ? 'always-proceed' : is, plan: s._meta?.antigravity?.tier?.name || '' }); begun = true; next();
} catch (e) { process.stderr.write(/auth/i.test(e.message || '') || e.code === -32000 ? 'Gemini is not logged in: open the Terminal and type agy login' : String(e.message || e)); p.kill(); setTimeout(() => process.exit(1), 300); }
