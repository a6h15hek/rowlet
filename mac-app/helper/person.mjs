// "May this be done?" goes to the app, which shows a window with "Allow" and "Don't allow". Used for Claude (ask.mjs) and for Gemini (gemini.mjs).
// Without an answer nothing is allowed.
import { createConnection } from 'node:net';
import { join } from 'node:path';
const WORDS = { Bash: ['run a command', (i) => `${i.description ? i.description + '\n\n' : ''}${i.command}`], Write: ['write a file', (i) => i.file_path], Edit: ['change a file', (i) => i.file_path], Read: ['read a file', (i) => i.file_path], WebFetch: ['read a website', (i) => i.url], WebSearch: ['search the web', (i) => i.query], mcp__playwright__browser_navigate: ['open a website', (i) => i.url] };
export function person(name, input) {
  return new Promise((done) => {
    const w = WORDS[name], what = w ? w[0] : `use ${name.replace(/^mcp__/, '').replace(/__/g, ': ').replace(/_/g, ' ')}`; let detail = ''; try { detail = w ? String(w[1](input)) : JSON.stringify(input, null, 1); } catch {}
    const c = createConnection(join(process.env.ROWLET_DATA || '', 'ask.sock')); let b = ''; const end = (v) => { clearTimeout(t); c.destroy(); done(v); }, t = setTimeout(() => end(false), 95000);
    c.on('connect', () => c.write(JSON.stringify({ what, detail: detail.slice(0, 4000) }) + '\n')); c.on('data', (d) => { b += d; if (b.includes('\n')) { try { end(JSON.parse(b).allow === true); } catch { end(false); } } }); c.on('error', () => end(false)); c.on('close', () => end(false));
  });
}
