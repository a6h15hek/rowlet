#!/usr/bin/env node
// Prints Rowlet's cloud notes without printing any secrets.
// Usage:
//   node tools/notes.mjs [--device main] [--kind ear] [--since 600] [--limit 100] [--json]
//   ROWLET_FAKEBASE=http://127.0.0.1:9555 node tools/notes.mjs
import { existsSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = dirname(HERE);

function arg(name, def = '') {
  const i = process.argv.indexOf('--' + name);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : def;
}
function flag(name) { return process.argv.includes('--' + name); }

async function loadTarget() {
  const dev = arg('device', 'main');
  if (process.env.ROWLET_FAKEBASE) {
    return { base: process.env.ROWLET_FAKEBASE.replace(/\/+$/, ''), dev, token: '' };
  }
  const fbPath = arg('firebase', join(ROOT, '../android-app/secret/firebase.json'));
  if (!existsSync(fbPath)) {
    throw new Error('Missing Firebase config file (pass --firebase PATH or set ROWLET_FAKEBASE)');
  }
  const fb = JSON.parse(readFileSync(fbPath, 'utf8'));
  const base = (fb.databaseURL || '').replace(/\/+$/, '');
  if (!base) throw new Error('Missing databaseURL in config');
  let token = process.env.ROWLET_AUTH_TOKEN || '';
  if (!token && fb.refreshToken && fb.apiKey) {
    const r = await fetch(`https://securetoken.googleapis.com/v1/token?key=${encodeURIComponent(fb.apiKey)}`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ grant_type: 'refresh_token', refresh_token: fb.refreshToken }),
    });
    if (!r.ok) throw new Error(`Sign-in failed (${r.status})`);
    const j = await r.json();
    token = j.id_token || '';
  }
  if (!token) throw new Error('Missing auth token (set ROWLET_AUTH_TOKEN or refreshToken)');
  return { base, dev, token };
}

function fmtTime(at) {
  if (!at) return '??:??:??';
  const d = new Date(at * 1000);
  return d.toLocaleTimeString('en-IN', { hour12: false, timeZone: 'Asia/Kolkata' });
}

(async () => {
  try {
    const { base, dev, token } = await loadTarget();
    const kindFilter = arg('kind');
    const sinceS = Number(arg('since', '0'));
    const limit = Number(arg('limit', '200'));
    const asJson = flag('json');

    const url = process.env.ROWLET_FAKEBASE
      ? `${base}/devices/${encodeURIComponent(dev)}/notes`
      : `${base}/devices/${encodeURIComponent(dev)}/notes.json?auth=${encodeURIComponent(token)}`;
    const r = await fetch(url);
    if (!r.ok) throw new Error(`Fetch failed (${r.status})`);
    const data = await r.json();
    if (!data || typeof data !== 'object') {
      if (asJson) console.log('[]');
      else console.log('(no notes)');
      return;
    }
    const cutoff = sinceS > 0 ? Math.floor(Date.now() / 1000) - sinceS : 0;
    let items = Object.entries(data)
      .filter(([, v]) => v && typeof v === 'object' && typeof v.at === 'number')
      .map(([id, v]) => ({ id, at: v.at, kind: v.kind || '?', text: v.text || '', ms: typeof v.ms === 'number' ? v.ms : null }))
      .filter((x) => (!kindFilter || x.kind === kindFilter) && (!cutoff || x.at >= cutoff))
      .sort((a, b) => a.at - b.at || a.id.localeCompare(b.id));
    if (limit > 0 && items.length > limit) items = items.slice(items.length - limit);

    if (asJson) {
      console.log(JSON.stringify(items, null, 2));
      return;
    }
    if (!items.length) {
      console.log('(no matching notes)');
      return;
    }
    for (const x of items) {
      const ms = x.ms !== null ? ` (${x.ms} ms)` : '';
      console.log(`${fmtTime(x.at)}  [${x.kind.padEnd(6)}]${ms}  ${x.text}`);
    }
  } catch (e) {
    console.error('error:', e.message);
    process.exit(1);
  }
})();
