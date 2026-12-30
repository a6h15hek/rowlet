// Claude Code asks here before it does anything that is not allowed already. The question goes to the app, which shows a window with "Allow" and "Don't allow".
// Without an answer nothing is allowed. This is a small MCP server with one tool, used with --permission-prompt-tool.
import { createInterface } from 'node:readline';
import { person } from './person.mjs';
const send = (id, result) => process.stdout.write(JSON.stringify({ jsonrpc: '2.0', id, result }) + '\n');
createInterface({ input: process.stdin }).on('line', async (l) => {
  let m; try { m = JSON.parse(l); } catch { return; } if (m.method === 'initialize') return send(m.id, { protocolVersion: m.params?.protocolVersion || '2025-06-18', capabilities: { tools: {} }, serverInfo: { name: 'rowlet', version: '1.0.0' } });
  if (m.method === 'ping') return send(m.id, {}); if (m.method === 'tools/list') return send(m.id, { tools: [{ name: 'ask_person', description: 'Asks the person in front of the Mac if this may be done.', inputSchema: { type: 'object', properties: { tool_name: { type: 'string' }, input: { type: 'object' }, tool_use_id: { type: 'string' } }, required: ['tool_name', 'input'] } }] });
  if (m.method === 'tools/call') { const a = m.params?.arguments || {}, yes = await person(String(a.tool_name || 'something'), a.input || {}); return send(m.id, { content: [{ type: 'text', text: JSON.stringify(yes ? { behavior: 'allow', updatedInput: a.input || {} } : { behavior: 'deny', message: 'The person did not allow this. Do not try it in another way. Say so in your SAY line.' }) }] }); }
  if (m.id !== undefined) process.stdout.write(JSON.stringify({ jsonrpc: '2.0', id: m.id, error: { code: -32601, message: 'unknown' } }) + '\n');
}).on('close', () => process.exit(0));
