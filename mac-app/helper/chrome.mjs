// What the app itself knows and does about Chrome, without Claude: is it open, which tabs are there, does one of them hang.
// Reads only addresses and titles of normal (never incognito) tabs, never what is on a page.
import { execFile } from 'node:child_process';
const OSA = process.env.ROWLET_OSASCRIPT || '/usr/bin/osascript', OPEN = process.env.ROWLET_OPEN || '/usr/bin/open', real = OSA === '/usr/bin/osascript', sleep = (ms) => new Promise((r) => setTimeout(r, ms));
export const run = (f, a, ms = 8000) => new Promise((r) => execFile(f, a, { timeout: ms }, (e, out, err) => { if (e && /-1743|not authori[sz]ed/i.test(err)) denied = true; r(e ? null : String(out)); }));
export let denied = false;                                                     // macOS was told "Don't allow" when it asked whether Rowlet may look at the tabs of Chrome
const LIST = `if application "Google Chrome" is not running then return "closed"
set d to "¦"
set o to "open" & linefeed
tell application "Google Chrome"
repeat with w in windows
if mode of w is not "incognito" then
if (index of w) = 1 then set o to o & "front" & d & (id of w) & linefeed
set a to active tab index of w
set n to count tabs of w
repeat with i from 1 to n
set x to tab i of w
set o to o & (id of w) & d & i & d & (i = a) & d & (loading of x) & d & (URL of x) & d & (title of x) & linefeed
end repeat
end if
end repeat
end tell
return o`;
export const running = async () => (real ? await run('/usr/bin/pgrep', ['-x', 'Google Chrome']) : await run(OSA, ['running'])) !== null;
let seen = false, inflight = null, empty = false;                               // empty: the app opened Chrome, so the empty first tab is nobody's
export let lastFrontWindow = '';
/// a list of all normal (non-incognito) tabs. []: Chrome is closed or has no window. null: macOS does not let the app look, or still asks the person
export async function tabs() {
  if (inflight) return Promise.race([inflight, sleep(8000).then(() => null)]);
  const first = !seen;
  const q = run(OSA, ['-e', LIST], first ? 120000 : 8000).then((out) => {
    inflight = null;
    if (out === null || !/^(closed|open)/.test(out)) return null;
    if (/^open/.test(out)) { seen = true; denied = false; }
    const lines = out.split('\n').slice(1).filter(Boolean);
    lastFrontWindow = '';
    const list = [];
    for (const l of lines) {
      if (l.startsWith('front¦')) { lastFrontWindow = l.slice(6).trim(); continue; }
      const [w, i, a, loading, url, ...t] = l.split('¦');
      list.push({ w, i: +i, active: a === 'true', loading: loading === 'true', url: url || '', title: t.join('¦') });
    }
    if (!lastFrontWindow && list.length) lastFrontWindow = list[0].w;
    return list;
  });
  inflight = q;
  return first ? Promise.race([q, sleep(8000).then(() => null)]) : q;
}
const id = (w) => String(w).replace(/[^0-9A-Za-z-]/g, ''), tell = (s, args = []) => run(OSA, ['-e', args.length ? `on run argv\ntell application "Google Chrome" to ${s}\nend run` : `tell application "Google Chrome" to ${s}`, ...args]);
export const front = (t) => tell(`set active tab index of window id ${id(t.w)} to ${t.i}`);
export const focus = (t) => tell(`set active tab index of window id ${id(t.w)} to ${t.i}\ntell application "Google Chrome" to set index of window id ${id(t.w)} to 1\ntell application "Google Chrome" to activate`);
export const setUrl = (t, url) => tell(`set URL of tab ${t.i} of window id ${id(t.w)} to (item 1 of argv)`, [String(url)]);
export const close = (t) => tell(`close tab ${t.i} of window id ${id(t.w)}`);
export const closeOthers = async (keep, snapshot = null) => {
  const l = snapshot || await tabs(); if (!l?.length) return 0;
  const others = l.filter((t) => t.w === keep.w && t.i !== keep.i).sort((a, b) => b.i - a.i);
  for (const t of others) await close(t);
  return others.length;
};
export const quit = async () => { if (await running()) await tell('quit'); for (let i = 0; i < 30 && await running(); i++) await sleep(200); return !(await running()); };
export const open = (url) => run(OPEN, ['-a', 'Google Chrome', ...(url ? ['--', url] : [])]);
export const video = (u) => {
  try {
    const x = new URL(String(u || ''));
    if (x.protocol !== 'https:' && x.protocol !== 'http:') return '';
    const h = x.hostname.toLowerCase();
    if (h === 'youtu.be') return /^\/([\w-]{6,})/.exec(x.pathname)?.[1] || '';
    if (!/^(?:www\.|m\.|music\.)?youtube\.com$/.test(h)) return '';
    if (x.pathname === '/watch') { const v = x.searchParams.get('v') || ''; return /^[\w-]{6,}$/.test(v) ? v : ''; }
    return /^\/(?:live|shorts)\/([\w-]{6,})/.exec(x.pathname)?.[1] || '';
  } catch { return ''; }
};
export const music = (l) => (l || []).filter((t) => {
  if (video(t.url)) return true;
  try { const x = new URL(String(t.url || '')); return (x.protocol === 'https:' || x.protocol === 'http:') && x.hostname.toLowerCase() === 'music.youtube.com'; } catch { return false; }
});
const waits = (t) => (t.url === 'about:blank' || !t.url || !t.title || /^Loading\b/.test(t.title)) && (t.loading || /^Loading\b/.test(t.title)),      // while a page is on its way, the tab has its address already, but no title
   asks = (t) => /^chrome-extension:\/\/[a-p]{32}\/connect\.html/.test(t.url);
/// Chrome shows the question whether Claude may connect. Only the person can answer it
export const asks_person = async () => ((await tabs()) || []).some(asks);
async function shut(list, l, note) { for (const t of list.sort((a, b) => b.i - a.i)) { if (l.filter((x) => x.w === t.w).length < 2) continue; note(`closes the extra tab ${video(t.url) ? t.title.slice(0, 60) : '(empty)'}`); await close(t); l.splice(l.indexOf(t), 1); } }      // from the right to the left: the numbers of the others stay

/// opens Chrome if it is closed or has no window, and waits until it is really there. Otherwise the browser tools of Claude start it themselves and hang for a minute on about:blank, because they are quicker than Chrome
export async function ready(note) {
  if (process.env.ROWLET_SKIP === 'ready') return true; let l = await running() ? await tabs() : []; if (l === null || l.length) return true;
  const t = Date.now(); note(await running() ? 'Chrome has no window: I open one' : 'Chrome is closed: I open it first'); empty = true; await open();
  while (Date.now() - t < 15000) { await sleep(400); l = await tabs(); if (l?.length && !l.some((x) => x.active && x.loading)) break; } if (l === null) await sleep(4000);
  await sleep(real ? 700 : 50); note(`Chrome is there after ${((Date.now() - t) / 1000).toFixed(1)} s`); return l === null || l.length > 0;
}
/// Chrome delays pages in tabs that nobody looks at, above all shortly after its start. In front it loads at once
export async function wake(note) { const t = (await tabs())?.find((x) => waits(x) && !x.active); if (!t) return false; note('the page hangs in a tab in the background: I bring it to the front'); await front(t); return true; }
/// before a second try: the tabs that hang go away
export async function sweep(note) { const l = await tabs(); if (l) await shut(l.filter((t) => waits(t) || asks(t)), l, note); }
/// after music has started: no empty tabs, the same song only once, and no older song that Lexa had started in another tab. Everything else belongs to the person and stays
export async function tidy(note, older = []) {
  const l = await tabs(); if (!l?.length) return null; const songs = l.filter((t) => video(t.url)), keep = songs.find((t) => t.active) || songs[songs.length - 1]; if (!keep) return null;
  await shut(l.filter((t) => t !== keep && ((video(t.url) && (video(t.url) === video(keep.url) || older.includes(video(t.url)))) || (!t.active && t.url === 'about:blank') || (empty && !t.active && t.w === keep.w && /^chrome:\/\/new-?tab/.test(t.url)))), l, note); empty = false; return keep;
}
