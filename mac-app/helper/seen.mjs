// Keeps in mind which page is open and what plays, out of the answers of the browser tool. Used for Claude (allow.mjs) and for Gemini (gemini.mjs)
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
const file = (n) => join(process.env.ROWLET_DATA || '', n);
export function seen(r) {
  const m = [...r.matchAll(/Page URL: ([^\s"\\]+)/g)].pop(), v = /\b(plays|paused) ([^"\\\n]{1,160})/.exec(r); if (m) writeFileSync(file('page.txt'), m[1], { mode: 0o600 });
  if (v) writeFileSync(file('plays.txt'), `${v[1]}\n${v[2].replace(/^\(\d+\)\s*/, '').replace(/\s*-\s*YouTube.*$/, '').trim()}\n`, { mode: 0o600 });
}
