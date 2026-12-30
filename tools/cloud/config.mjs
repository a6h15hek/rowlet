#!/usr/bin/env node
// Shows, checks, signs (HMAC-SHA256), and sends Rowlet settings (Part 1 of CLOUD.md).
// Never prints any secret or key.
//
// Usage:
//   node tools/config.mjs show [--device main]
//   node tools/config.mjs check <values.json> [--version N] [--note "..."]
//   node tools/config.mjs send  <values.json> [--version N] [--note "..."] [--device main]
//   node tools/config.mjs sign  <values.json> --version N [--note "..."]     (prints signed JSON, reads key from env ROWLET_HMAC_KEY or firebase.json)
import { createHmac } from 'node:crypto';
import { existsSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = dirname(HERE);

// Must match src/components/rowlet/config.h exactly
export const CONFIG_TABLE = {
  ear1_limit:        { float: true,  min: 0.30, def: 0.75,  max: 0.98 },
  ear2_limit:        { float: true,  min: 0.30, def: 0.93,  max: 0.99 },
  weak_limit:        { float: true,  min: 0.15, def: 0.50,  max: 0.95 },
  weak_gap_s:        { float: false, min: 2,    def: 8,     max: 60 },
  weak_per_hour:     { float: false, min: 0,    def: 20,    max: 60 },
  weak_drop_db:      { float: false, min: 4,    def: 12,    max: 30 },
  weak_last_low_ms:  { float: false, min: 150,  def: 450,   max: 1000 },
  weak_end_ms:       { float: false, min: 250,  def: 600,   max: 1500 },
  name_long_ms:      { float: false, min: 250,  def: 620,   max: 1500 },
  join_ms:           { float: false, min: 400,  def: 1400,  max: 4000 },
  split_ms:          { float: false, min: 300,  def: 900,   max: 3000 },
  most_ms:           { float: false, min: 3000, def: 10500, max: 20000 },
  song_ms:           { float: false, min: 1000, def: 3200,  max: 8000 },
  last_quiet_ms:     { float: false, min: 200,  def: 520,   max: 1500 },
  patience_ms:       { float: false, min: 800,  def: 1600,  max: 6000 },
  patience_began_ms: { float: false, min: 1200, def: 3200,  max: 8000 },
  patience_max_ms:   { float: false, min: 3000, def: 6000,  max: 15000 },
  music_listen_ms:   { float: false, min: 1000, def: 2600,  max: 6000 },
};
const MAX_RULES_BYTES = 16384;

function arg(name, def = '') {
  const i = process.argv.indexOf('--' + name);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : def;
}

export function validateValues(values) {
  if (!values || typeof values !== 'object' || Array.isArray(values)) {
    throw new Error('values must be a JSON object');
  }
  const resolved = {};
  for (const [k, spec] of Object.entries(CONFIG_TABLE)) resolved[k] = spec.def;
  const out = {};
  for (const [k, v] of Object.entries(values)) {
    if (k === 'rules') {
      if (typeof v !== 'string') throw new Error('rules must be a string');
      const len = Buffer.byteLength(v, 'utf8');
      if (len > MAX_RULES_BYTES) throw new Error(`rules too large (${len} > ${MAX_RULES_BYTES} bytes)`);
      out[k] = v;
      continue;
    }
    const spec = CONFIG_TABLE[k];
    if (!spec) throw new Error(`unknown setting: ${k}`);
    if (typeof v !== 'number' || !Number.isFinite(v)) throw new Error(`${k} must be a number`);
    if (spec.float) {
      const r = Math.round(v * 100) / 100;
      if (r < spec.min || r > spec.max) throw new Error(`${k} ${v} outside ${spec.min}..${spec.max}`);
      out[k] = r;
      resolved[k] = r;
    } else {
      if (!Number.isInteger(v)) throw new Error(`${k} must be an integer`);
      if (v < spec.min || v > spec.max) throw new Error(`${k} ${v} outside ${spec.min}..${spec.max}`);
      out[k] = v;
      resolved[k] = v;
    }
  }
  if (resolved.patience_max_ms < resolved.patience_ms || resolved.patience_max_ms < resolved.patience_began_ms) {
    throw new Error('patience_max_ms must be >= patience_ms and patience_began_ms');
  }
  return out;
}

export function canonicalConfig(version, values) {
  const keys = Object.keys(values).sort();
  let s = `config|${version}\n`;
  for (const k of keys) {
    if (k === 'rules') {
      const v = values[k];
      s += `rules:${Buffer.byteLength(v, 'utf8')}=${v}\n`;
    } else if (CONFIG_TABLE[k].float) {
      s += `${k}=${Number(values[k]).toFixed(2)}\n`;
    } else {
      s += `${k}=${values[k]}\n`;
    }
  }
  return s;
}

export function signConfig(hmacKey, version, values, note = '', at = Math.floor(Date.now() / 1000)) {
  if (!/^[0-9a-fA-F]{64}$/.test(hmacKey)) throw new Error('missing or invalid link key');
  if (!Number.isInteger(version) || version < 1) throw new Error('version must be an integer >= 1');
  const cleanVals = validateValues(values);
  const sig = createHmac('sha256', hmacKey).update(canonicalConfig(version, cleanVals), 'utf8').digest('hex');
  return { version, at, note: String(note || '').slice(0, 120), values: cleanVals, sig };
}

async function loadFirebase(dev) {
  if (process.env.ROWLET_FAKEBASE) {
    return { base: process.env.ROWLET_FAKEBASE.replace(/\/+$/, ''), dev, token: '', hmacKey: process.env.ROWLET_HMAC_KEY || '', fake: true };
  }
  const fbPath = arg('firebase', join(ROOT, '../android-app/secret/firebase.json'));
  if (!existsSync(fbPath)) throw new Error('Missing Firebase config (pass --firebase PATH or set ROWLET_FAKEBASE)');
  const fb = JSON.parse(readFileSync(fbPath, 'utf8'));
  const base = (fb.databaseURL || '').replace(/\/+$/, '');
  const hmacKey = process.env.ROWLET_HMAC_KEY || fb.hmacKey || '';
  let token = process.env.ROWLET_AUTH_TOKEN || '';
  if (!token && fb.refreshToken && fb.apiKey) {
    const r = await fetch(`https://securetoken.googleapis.com/v1/token?key=${encodeURIComponent(fb.apiKey)}`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ grant_type: 'refresh_token', refresh_token: fb.refreshToken }),
    });
    if (!r.ok) throw new Error(`Sign-in failed (${r.status})`);
    token = (await r.json()).id_token || '';
  }
  return { base, dev, token, hmacKey, fake: false };
}

async function getJson(target, path) {
  const url = target.fake
    ? `${target.base}/devices/${encodeURIComponent(target.dev)}/${path}`
    : `${target.base}/devices/${encodeURIComponent(target.dev)}/${path}.json?auth=${encodeURIComponent(target.token)}`;
  const r = await fetch(url);
  if (!r.ok) throw new Error(`GET ${path} failed (${r.status})`);
  return r.json();
}

async function putJson(target, path, body) {
  const url = target.fake
    ? `${target.base}/devices/${encodeURIComponent(target.dev)}/${path}`
    : `${target.base}/devices/${encodeURIComponent(target.dev)}/${path}.json?auth=${encodeURIComponent(target.token)}`;
  const r = await fetch(url, {
    method: target.fake ? 'POST' : 'PUT',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(body),
  });
  if (!r.ok) throw new Error(`PUT ${path} failed (${r.status})`);
}

async function main() {
  const cmd = process.argv[2] || 'show';
  const dev = arg('device', 'main');

  if (cmd === 'show') {
    const target = await loadFirebase(dev);
    const cloud = await getJson(target, 'config');
    const running = await getJson(target, 'state/config');
    console.log('cloud version:', cloud?.version ?? 'none', cloud?.note ? `(${cloud.note})` : '');
    console.log('running:', running ? JSON.stringify(running) : 'unknown');
    return;
  }

  const file = process.argv[3];
  if (!file) throw new Error(`usage: node tools/config.mjs ${cmd} <values.json>`);
  const parsed = JSON.parse(readFileSync(file, 'utf8'));
  const rawVals = parsed && parsed.values && typeof parsed.values === 'object' ? parsed.values : parsed;
  const cleanVals = validateValues(rawVals);

  if (cmd === 'check') {
    console.log(`OK: ${Object.keys(cleanVals).length} setting(s) valid`);
    return;
  }

  if (cmd === 'sign') {
    const ver = Number(arg('version', String(parsed.version || 0)));
    const note = arg('note', parsed.note || '');
    const key = process.env.ROWLET_HMAC_KEY || (() => {
      const fbPath = arg('firebase', join(ROOT, '../android-app/secret/firebase.json'));
      return existsSync(fbPath) ? (JSON.parse(readFileSync(fbPath, 'utf8')).hmacKey || '') : '';
    })();
    const obj = signConfig(key, ver, cleanVals, note);
    console.log(JSON.stringify(obj, null, 2));
    return;
  }

  if (cmd === 'send') {
    const target = await loadFirebase(dev);
    const curCloud = await getJson(target, 'config');
    const curVer = Number(curCloud?.version || 0);
    const verArg = arg('version');
    const ver = verArg ? Number(verArg) : (parsed.version > curVer ? Number(parsed.version) : curVer + 1);
    const note = arg('note', parsed.note || '');
    const obj = signConfig(target.hmacKey, ver, cleanVals, note);
    await putJson(target, 'config', obj);
    console.log(`sent config version ${obj.version} (${Object.keys(obj.values).length} setting(s))`);
    return;
  }

  throw new Error(`unknown command: ${cmd}`);
}

const isMain = process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1];
if (isMain) {
  main().catch((e) => { console.error('error:', e.message); process.exit(1); });
}
