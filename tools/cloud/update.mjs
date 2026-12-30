#!/usr/bin/env node
// manage signed Ed25519 firmware updates for Rowlet.
// NEVER prints any secret or private key.
//
// Commands:
//   node tools/update.mjs keygen [--force]
//   node tools/update.mjs sign <firmware.bin> --version <N> [--note "what is new"] [--out <dir>]
//   node tools/update.mjs push <firmware.bin> --version <N> [--note "what is new"]
//   node tools/update.mjs show
//   node tools/update.mjs delete
//
// Environment:
//   ROWLET_UPDATE_KEY  path to Ed25519 private key PEM (default: secret/update.key)
//   ROWLET_FAKEBASE    local fakebase admin URL (e.g. http://127.0.0.1:9555)
//   ROWLET_DEVICE_ID   device ID in RTDB (default: main)
//   ROWLET_DB_AUTH     optional Firebase database auth token/secret for live push/delete (never printed)
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const DEFAULT_KEY = path.join(ROOT, 'secret', 'update.key');
const DEFAULT_PUB = path.join(ROOT, 'secret', 'update.pub');
const PIECE_SIZE = 65536;
const FW_SIZE_MAX = 4 * 1024 * 1024;
const DEV = process.env.ROWLET_DEVICE_ID || 'main';
const KEY_PATH = process.env.ROWLET_UPDATE_KEY || DEFAULT_KEY;
const PUB_PATH = KEY_PATH.replace(/\.key$/, '') + '.pub';

function argVal(args, flag, fallback = '') {
  const i = args.indexOf(flag);
  return i >= 0 && i + 1 < args.length ? args[i + 1] : fallback;
}

function rawPubBytes(pubKeyObj) {
  // DER SPKI for Ed25519 is fixed 44 bytes: 12-byte header + 32-byte raw key
  const der = pubKeyObj.export({ type: 'spki', format: 'der' });
  if (der.length !== 44) throw new Error('unexpected Ed25519 SPKI length');
  return der.subarray(12);
}

function formatCArray(buf) {
  const rows = [];
  for (let i = 0; i < buf.length; i += 8) {
    rows.push('  ' + [...buf.subarray(i, i + 8)].map(b => '0x' + b.toString(16).padStart(2, '0')).join(', '));
  }
  return rows.join(',\n');
}

function manifestText(version, size, sha256Hex) {
  return `rowlet-fw-v1\nversion=${version}\nsize=${size}\nsha256=${sha256Hex}\n`;
}

function dbConfig() {
  if (process.env.ROWLET_FAKEBASE) {
    return { base: process.env.ROWLET_FAKEBASE.replace(/\/+$/, ''), auth: '', fake: true };
  }
  const fbPath = path.resolve(ROOT, '../android-app/secret/firebase.json');
  const fb = JSON.parse(fs.readFileSync(fbPath, 'utf8'));
  return { base: fb.databaseURL.replace(/\/+$/, ''), auth: process.env.ROWLET_DB_AUTH || '', fake: false };
}

async function dbReq(method, subPath, body) {
  const cfg = dbConfig();
  const q = cfg.auth ? `?auth=${encodeURIComponent(cfg.auth)}` : '';
  const url = cfg.fake ? `${cfg.base}/${subPath}` : `${cfg.base}/${subPath}.json${q}`;
  const res = await fetch(url, {
    method,
    headers: body !== undefined ? { 'Content-Type': 'application/json' } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  if (!res.ok) {
    throw new Error(`${method} ${subPath} failed (HTTP ${res.status})`);
  }
  const txt = await res.text();
  return txt ? JSON.parse(txt) : null;
}

function buildUpdate(binPath, version, note) {
  if (!Number.isInteger(version) || version < 1 || version > 1000000000) {
    throw new Error('version must be a positive integer');
  }
  const fw = fs.readFileSync(binPath);
  if (fw.length < 1 || fw.length > FW_SIZE_MAX) {
    throw new Error(`firmware size out of range: ${fw.length} bytes`);
  }
  if (!fs.existsSync(KEY_PATH)) {
    throw new Error(`missing private key at ${KEY_PATH} (run: node tools/update.mjs keygen)`);
  }
  const privPem = fs.readFileSync(KEY_PATH, 'utf8');
  const priv = crypto.createPrivateKey(privPem);
  const sha = crypto.createHash('sha256').update(fw).digest('hex');
  const manifest = manifestText(version, fw.length, sha);
  const sig = crypto.sign(null, Buffer.from(manifest, 'utf8'), priv).toString('hex');
  const pieces = [];
  for (let off = 0; off < fw.length; off += PIECE_SIZE) {
    pieces.push(fw.subarray(off, Math.min(fw.length, off + PIECE_SIZE)).toString('base64'));
  }
  const meta = {
    version,
    size: fw.length,
    piece_size: PIECE_SIZE,
    pieces: pieces.length,
    sha256: sha,
    sig,
    note: String(note || '').slice(0, 200),
    at: Math.floor(Date.now() / 1000),
  };
  return { meta, pieces };
}

async function cmdKeygen(args) {
  const force = args.includes('--force');
  if (fs.existsSync(KEY_PATH) && !force) {
    throw new Error(`key already exists at ${KEY_PATH} (use --force to replace)`);
  }
  fs.mkdirSync(path.dirname(KEY_PATH), { recursive: true });
  const { publicKey, privateKey } = crypto.generateKeyPairSync('ed25519');
  const privPem = privateKey.export({ type: 'pkcs8', format: 'pem' });
  fs.writeFileSync(KEY_PATH, privPem, { mode: 0o600 });
  fs.chmodSync(KEY_PATH, 0o600);
  const pubRaw = rawPubBytes(publicKey);
  fs.writeFileSync(PUB_PATH, pubRaw.toString('hex') + '\n', { mode: 0o644 });
  console.log(`saved secret key (mode 0600): ${path.relative(ROOT, KEY_PATH)}`);
  console.log(`public key (hex): ${pubRaw.toString('hex')}`);
  console.log('paste into src/components/rowlet/update_key.h:');
  console.log(`static constexpr uint8_t UPDATE_PUBKEY[32] = {\n${formatCArray(pubRaw)}\n};`);
}

function cmdSign(args) {
  const binPath = args[0];
  if (!binPath) throw new Error('usage: sign <firmware.bin> --version <N> [--note "..."] [--out <dir>]');
  const version = parseInt(argVal(args, '--version', '0'), 10);
  const note = argVal(args, '--note', '');
  const outDir = argVal(args, '--out', '');
  const { meta, pieces } = buildUpdate(binPath, version, note);
  if (outDir) {
    fs.mkdirSync(path.join(outDir, 'pieces'), { recursive: true });
    fs.writeFileSync(path.join(outDir, 'meta.json'), JSON.stringify(meta, null, 2) + '\n');
    pieces.forEach((p, i) => fs.writeFileSync(path.join(outDir, 'pieces', `${i}.b64`), p));
    console.log(`signed v${meta.version} (${meta.size} bytes, ${meta.pieces} pieces) -> ${outDir}`);
  } else {
    console.log(JSON.stringify({ meta, pieces }));
  }
}

async function cmdPush(args) {
  const binPath = args[0];
  if (!binPath) throw new Error('usage: push <firmware.bin> --version <N> [--note "..."]');
  const version = parseInt(argVal(args, '--version', '0'), 10);
  const note = argVal(args, '--note', '');
  const { meta, pieces } = buildUpdate(binPath, version, note);
  const cfg = dbConfig();
  const method = cfg.fake ? 'POST' : 'PUT';
  // Upload pieces first, then meta so Rowlet never sees half-uploaded metadata
  await dbReq(method, `devices/${DEV}/update/pieces`, null);
  for (let i = 0; i < pieces.length; i++) {
    await dbReq(method, `devices/${DEV}/update/pieces/${i}`, pieces[i]);
  }
  await dbReq(method, `devices/${DEV}/update/meta`, meta);
  console.log(`pushed v${meta.version} (${meta.size} bytes, ${meta.pieces} pieces, sha256 ${meta.sha256.slice(0, 12)}...)`);
}

async function cmdShow() {
  const meta = await dbReq('GET', `devices/${DEV}/update/meta`);
  const pieces = await dbReq('GET', `devices/${DEV}/update/pieces`);
  if (!meta) {
    console.log('update: none');
    return;
  }
  const count = pieces && typeof pieces === 'object' ? Object.keys(pieces).length : (Array.isArray(pieces) ? pieces.filter(Boolean).length : 0);
  console.log(`version: ${meta.version}`);
  console.log(`size: ${meta.size} bytes`);
  console.log(`pieces: ${count}/${meta.pieces}`);
  console.log(`sha256: ${String(meta.sha256 || '').slice(0, 16)}...`);
  console.log(`note: ${meta.note || ''}`);
}

async function cmdDelete() {
  const cfg = dbConfig();
  if (cfg.fake) {
    await dbReq('POST', `devices/${DEV}/update`, null);
  } else {
    await dbReq('DELETE', `devices/${DEV}/update`);
  }
  console.log('update deleted from database');
}

const [, , cmd, ...rest] = process.argv;
try {
  if (cmd === 'keygen') await cmdKeygen(rest);
  else if (cmd === 'sign') cmdSign(rest);
  else if (cmd === 'push') await cmdPush(rest);
  else if (cmd === 'show') await cmdShow();
  else if (cmd === 'delete') await cmdDelete();
  else {
    console.error('usage: node tools/update.mjs <keygen|sign|push|show|delete>');
    process.exit(2);
  }
} catch (err) {
  console.error('error:', err.message);
  process.exit(1);
}
