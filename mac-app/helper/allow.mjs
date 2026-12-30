// Runs before and after every step in the browser. If the person has switched on "YouTube without asking me" in the app, steps on youtube.com go through without a question.
// For everything else it says nothing: then Claude Code decides as always, and asks the person. The switch counts at once, for every single step.
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { seen } from './seen.mjs';
const file = (n) => join(process.env.ROWLET_DATA || '', n), read = (n) => { try { return readFileSync(file(n), 'utf8'); } catch { return ''; } };
const switched_on = read('youtube.txt').trim() === 'yes';
const good = (u) => { try { const x = new URL(u); return switched_on && x.protocol === 'https:' && !x.username && ['youtube.com', 'www.youtube.com', 'm.youtube.com', 'music.youtube.com'].includes(x.hostname.toLowerCase()); } catch { return false; } };
let text = ''; for await (const c of process.stdin) text += c; let q = {}; try { q = JSON.parse(text); } catch {}
const name = String(q.tool_name || '').replace(/^mcp__playwright__/, ''), input = q.tool_input || {};
if (process.argv[2] === 'after') {                                            // which page is open now?
  seen(typeof q.tool_response === 'string' ? q.tool_response : JSON.stringify(q.tool_response ?? '')); process.exit(0);
}
const here = good(read('page.txt').trim()), code = String(input.function || ''); let yes = false;
if (name === 'browser_navigate') yes = good(input.url);
else if (['browser_snapshot', 'browser_click', 'browser_hover', 'browser_type', 'browser_press_key', 'browser_wait_for', 'browser_find', 'browser_navigate_back', 'browser_select_option'].includes(name)) yes = here;
else if (name === 'browser_evaluate') yes = here && !/cookie|storage|indexedDB|caches|fetch|XMLHttpRequest|sendBeacon|WebSocket|EventSource|import\s*\(|\beval\b|Function\s*\(|\.click\s*\(|submit|dispatchEvent|innerHTML|outerHTML|postMessage|\bopen\s*\(|location\s*[.=]|\.(src|href|value)\s*=[^=]/i.test(code) && (code.match(/https?:\/\/[^\s'"`)]+/g) || []).every(good);
if (yes) process.stdout.write(JSON.stringify({ hookSpecificOutput: { hookEventName: 'PreToolUse', permissionDecision: 'allow', permissionDecisionReason: 'the person allowed YouTube without a question' } }));
