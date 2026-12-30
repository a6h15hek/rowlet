// Reads Gemini quota only (never Claude) from `agy usage --json`, matching ../mac-app/helper/google.mjs
import { execFile } from 'node:child_process';
import { existsSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';

export function findAgy() {
  return ['/opt/homebrew/bin/agy', join(homedir(), '.local/bin/agy'), '/usr/local/bin/agy']
    .find((p) => existsSync(p)) || '';
}

export function fetchGeminiLimit() {
  const bin = findAgy();
  if (!bin) return Promise.resolve(null);
  return new Promise((resolve) => {
    execFile(bin, ['usage', '--json'], { timeout: 25000 }, (err, stdout) => {
      if (err || !stdout) return resolve(null);
      try {
        const j = JSON.parse(stdout);
        const groups = j?.command?.data?.groups || [];
        const gem = groups.find((g) => /gemini/i.test(g?.name || '')) || groups[0];
        if (!gem?.buckets?.length) return resolve(null);
        const b5h = gem.buckets.find((b) => /5h/i.test(b.window || b.id || ''));
        const bWk = gem.buckets.find((b) => /week/i.test(b.window || b.id || ''));
        resolve({
          updated_at: Math.floor(Date.now() / 1000),
          five_hour: b5h ? {
            remaining: Number(b5h.remaining_fraction),
            percent: Math.round(Number(b5h.remaining_fraction) * 100),
            reset_time: b5h.reset_time || '',
            description: b5h.description || '',
          } : null,
          weekly: bWk ? {
            remaining: Number(bWk.remaining_fraction),
            percent: Math.round(Number(bWk.remaining_fraction) * 100),
            reset_time: bWk.reset_time || '',
            description: bWk.description || '',
          } : null,
        });
      } catch {
        resolve(null);
      }
    });
  });
}

if (import.meta.url === `file://${process.argv[1]}`) {
  fetchGeminiLimit().then((r) => console.log(JSON.stringify(r, null, 2)));
}
