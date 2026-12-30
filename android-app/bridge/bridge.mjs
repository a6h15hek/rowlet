// Local Node stand-in bridging Rowlet (real or fake/) on the LAN with Firebase RTDB.
// Zero external dependencies (uses Node 20+ built-in fetch & crypto).
//
// Two locks:
//  1. Firebase Anonymous Auth UID stored in secret/bridge.json; DB rules allow only rowlet_uid and phone_uid.
//  2. Every incoming command is verified with HMAC-SHA256 + timestamp window + nonce replay protection
//     + idempotent command ID tracking so interrupted commands are never executed twice.
import http from 'node:http';
import { existsSync, mkdirSync, readFileSync, writeFileSync, chmodSync, renameSync } from 'node:fs';
import { execFile } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { makeKey, verifyCommand } from './sign.mjs';
import { fetchGeminiLimit } from './gemini-limit.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = dirname(HERE);
const SECRET_DIR = process.env.ROWLET_SECRET_DIR || join(ROOT, 'secret');
const BRIDGE_FILE = join(SECRET_DIR, 'bridge.json');
const FB_FILE = join(SECRET_DIR, 'firebase.json');

const ROWLET_HOST = process.env.ROWLET_HOST || 'rowlet.local:8080';
const DEVICE_ID = process.env.ROWLET_DEVICE_ID || 'main';
const PAIR_PORT = Number(process.env.PAIR_PORT || 18088);
const PAIR_HOST = process.env.PAIR_HOST || '0.0.0.0';
const POLL_MS = Number(process.env.STATE_POLL_MS || 1500);
const ALLOW_REAL_ACTIONS = process.env.ROWLET_ALLOW_REAL_ACTIONS === '1';
const NONCE_TTL_MS = 10 * 60 * 1000;
const TALK_TTL_SEC = 3600;

mkdirSync(SECRET_DIR, { recursive: true, mode: 0o700 });

function saveJson(path, obj) {
  const tmp = `${path}.${process.pid}.tmp`;
  writeFileSync(tmp, JSON.stringify(obj, null, 2) + '\n', { mode: 0o600 });
  renameSync(tmp, path);
  try { chmodSync(path, 0o600); } catch {}
}

function loadJson(path, fallback = null) {
  try { return JSON.parse(readFileSync(path, 'utf8')); } catch { return fallback; }
}

const fb = loadJson(FB_FILE);
if (!fb || !fb.apiKey || !fb.databaseURL) {
  console.error('Missing secret/firebase.json with { apiKey, databaseURL }. Run Firebase setup first.');
  process.exit(1);
}
const DB_URL = fb.databaseURL.replace(/\/+$/, '');

let cfg = loadJson(BRIDGE_FILE, {}) || {};
if (!cfg.hmacKey || !/^[0-9a-f]{64}$/.test(cfg.hmacKey)) {
  cfg.hmacKey = makeKey();
  saveJson(BRIDGE_FILE, cfg);
}

let idToken = '';
let tokenExpiresAt = 0;
let rowletUid = cfg.rowletUid || '';
let cachedRowletUrl = '';
let lastStateHash = '';
let lastTalkPrune = 0;
let lastGeminiPush = 0;
let cachedGeminiLimit = null;
let pairOpenUntil = Date.now() + 5 * 60 * 1000; // also controllable via CLI flag / local endpoint
if (process.env.PAIR_OPEN === '1') pairOpenUntil = Date.now() + 30 * 60 * 1000;

// Anti-replay + idempotency
const seenNonces = new Map(); // nonce -> seenAtMs
const ackedCmds = new Map();  // cmdId -> ackObj

function pruneCaches() {
  const now = Date.now();
  for (const [n, ts] of seenNonces) {
    if (now - ts > NONCE_TTL_MS) seenNonces.delete(n);
  }
  for (const [id, ack] of ackedCmds) {
    if (now - ack.at * 1000 > NONCE_TTL_MS) ackedCmds.delete(id);
  }
}

// ------------------------------------------------------------------ Firebase Auth REST
async function ensureAuth() {
  if (idToken && Date.now() < tokenExpiresAt - 60000) return idToken;

  if (cfg.refreshToken) {
    const r = await fetch(`https://securetoken.googleapis.com/v1/token?key=${encodeURIComponent(fb.apiKey)}`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: `grant_type=refresh_token&refresh_token=${encodeURIComponent(cfg.refreshToken)}`,
      signal: AbortSignal.timeout(10000),
    });
    if (r.ok) {
      const j = await r.json();
      idToken = j.id_token;
      rowletUid = j.user_id || rowletUid;
      cfg.refreshToken = j.refresh_token || cfg.refreshToken;
      cfg.rowletUid = rowletUid;
      tokenExpiresAt = Date.now() + Number(j.expires_in || 3600) * 1000;
      saveJson(BRIDGE_FILE, cfg);
      return idToken;
    }
  }

  const r = await fetch(`https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=${encodeURIComponent(fb.apiKey)}`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ returnSecureToken: true }),
    signal: AbortSignal.timeout(10000),
  });
  if (!r.ok) throw new Error(`Firebase anonymous auth failed: ${r.status} ${await r.text()}`);
  const j = await r.json();
  idToken = j.idToken;
  rowletUid = j.localId;
  cfg.refreshToken = j.refreshToken;
  cfg.rowletUid = rowletUid;
  tokenExpiresAt = Date.now() + Number(j.expiresIn || 3600) * 1000;
  saveJson(BRIDGE_FILE, cfg);
  console.log(`Authenticated bridge (uid suffix ...${rowletUid.slice(-6)})`);
  return idToken;
}

async function fbReq(method, path, body) {
  const token = await ensureAuth();
  const sep = path.includes('?') ? '&' : '?';
  const r = await fetch(`${DB_URL}/${path}.json${sep}auth=${encodeURIComponent(token)}`, {
    method,
    headers: body !== undefined ? { 'Content-Type': 'application/json' } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
    signal: AbortSignal.timeout(10000),
  });
  if (!r.ok) throw new Error(`Firebase ${method} ${path} failed: ${r.status}`);
  if (r.status === 204) return null;
  return r.json();
}

// ------------------------------------------------------------------ Rowlet LAN resolution
function dscacheutil(host) {
  return new Promise((resolve) => {
    execFile('/usr/bin/dscacheutil', ['-q', 'host', '-a', 'name', host], { timeout: 5000 }, (_e, out) => {
      resolve(/^ip_address:\s*([\d.]+)/m.exec(out || '')?.[1] || '');
    });
  });
}

async function rowletUrl(path) {
  if (!cachedRowletUrl) {
    const [host, port = '8080'] = ROWLET_HOST.split(':');
    let ip = host;
    if (!/^[\d.]+$/.test(host)) {
      ip = (await dscacheutil(host)) || host;
    }
    cachedRowletUrl = `http://${ip}:${port}`;
  }
  return `${cachedRowletUrl}${path}`;
}

async function rowletGet(path) {
  try {
    const r = await fetch(await rowletUrl(path), { signal: AbortSignal.timeout(3000) });
    if (!r.ok) throw new Error(`HTTP ${r.status}`);
    return await r.json();
  } catch (e) {
    cachedRowletUrl = '';
    throw e;
  }
}

async function rowletPostDo(line) {
  try {
    const r = await fetch(await rowletUrl('/do'), {
      method: 'POST',
      headers: { 'Content-Type': 'text/plain; charset=utf-8' },
      body: line,
      signal: AbortSignal.timeout(10000),
    });
    const text = await r.text();
    if (!r.ok) throw new Error(`HTTP ${r.status}: ${text}`);
    return text;
  } catch (e) {
    cachedRowletUrl = '';
    throw e;
  }
}

// ------------------------------------------------------------------ Safety gate for real devices
function isQuietHours() {
  const h = new Date().getHours();
  return h >= 22 || h < 9;
}

function isLocalFake() {
  return ROWLET_HOST.startsWith('127.0.0.1') || ROWLET_HOST.startsWith('localhost');
}

function toRowletCommand(cmd, arg, speak) {
  const a = arg == null ? '' : String(arg);
  switch (cmd) {
    case 'say': return `say ${a}`;
    case 'volume': return `volume ${Math.max(10, Math.min(100, Number(a) || 10))}`;
    case 'mute': return 'mute';
    case 'press': return 'press';
    case 'silent': return `silent ${a === '1' || a === 'true' ? '1' : '0'}`;
    case 'send': return `send ${a}`;
    case 'ac': return isLocalFake() ? `ac ${a}` : `say ${a}`;
    case 'timer': return isLocalFake() ? `timer ${a}` : `say ${a}`;
    case 'ping': return null;
    default: throw new Error(`Unknown command: ${cmd}`);
  }
}

async function executeCommand(c) {
  const nowSec = Math.floor(Date.now() / 1000);
  if (ackedCmds.has(c.id)) {
    return ackedCmds.get(c.id); // Already executed — never run twice!
  }
  const v = verifyCommand(cfg.hmacKey, c, nowSec, seenNonces);
  if (!v.ok) {
    console.warn(`Rejected cmd ${c?.id || '?'}: ${v.why}`);
    return { id: String(c?.id || ''), ok: false, error: v.why, at: nowSec };
  }
  seenNonces.set(c.nonce, Date.now());

  if (c.cmd === 'ping') {
    const ack = { id: c.id, ok: true, reply: 'pong', at: nowSec };
    ackedCmds.set(c.id, ack);
    return ack;
  }

  const line = toRowletCommand(c.cmd, c.arg, c.speak);
  const safeReadOnly = c.cmd === 'silent';
  if (!isLocalFake() && !ALLOW_REAL_ACTIONS && !safeReadOnly) {
    const ack = { id: c.id, ok: false, error: 'blocked by bridge safety gate (real device actions disabled)', at: nowSec };
    ackedCmds.set(c.id, ack);
    return ack;
  }

  let silenced = false;
  try {
    // When remote wish asks for silence or during quiet hours, silence first and restore after.
    if (!isLocalFake() && (!c.speak || isQuietHours()) && c.cmd !== 'silent') {
      await rowletPostDo('silent 1');
      silenced = true;
    }
    const reply = await rowletPostDo(line);
    const ack = { id: c.id, ok: true, reply: String(reply).slice(0, 1200), at: Math.floor(Date.now() / 1000) };
    ackedCmds.set(c.id, ack);
    return ack;
  } catch (e) {
    const ack = { id: c.id, ok: false, error: String(e.message || e).slice(0, 200), at: Math.floor(Date.now() / 1000) };
    ackedCmds.set(c.id, ack);
    return ack;
  } finally {
    if (silenced && !isQuietHours()) {
      await rowletPostDo('silent 0').catch(() => {});
    }
  }
}

// ------------------------------------------------------------------ Publish state & prune old talks
async function publishGeminiLoop() {
  for (;;) {
    try {
      const gl = await fetchGeminiLimit();
      if (gl) {
        cachedGeminiLimit = gl;
        await fbReq('PUT', `devices/${DEVICE_ID}/gemini_limit`, gl);
      }
    } catch {}
    await new Promise((r) => setTimeout(r, 5 * 60 * 1000));
  }
}

async function publishStateLoop() {
  for (;;) {
    pruneCaches();
    try {
      const s = await rowletGet('/state');
      const talks = Array.isArray(s.talks) ? s.talks.filter((t) => t.at >= Math.floor(Date.now() / 1000) - TALK_TTL_SEC) : null;
      let faceB64 = typeof s.face === 'string' ? s.face : null;
      if (!faceB64) {
        try {
          const fr = await fetch(await rowletUrl('/face'), { signal: AbortSignal.timeout(1500) });
          if (fr.ok) {
            const ab = Buffer.from(await fr.arrayBuffer());
            if (ab.length === 860 && ab[0] === 0x52 && ab[1] === 0x46) {
              faceB64 = ab.toString('base64');
            }
          }
        } catch {}
      }
      const pub = {
        online: !!s.online,
        rssi: s.rssi ?? 0,
        phase: s.phase ?? 0,
        mood: s.mood || 'idle',
        model: s.model || '',
        line: !!s.line,
        volume: s.volume ?? -1,
        muted: typeof s.muted === 'boolean' ? s.muted : null,
        silent: typeof s.silent === 'boolean' ? s.silent : null,
        ac_state: s.ac_state || null,
        theatre: s.theatre || null,
        music: s.music || null,
        timers: Array.isArray(s.timers) ? s.timers : null,
        last: s.last || null,
        ram: s.ram ?? null,
        ram_low: s.ram_low ?? null,
        up: s.up ?? null,
        lost: s.lost ?? null,
        late: s.late ?? null,
        quiet: s.quiet ?? null,
        level: s.level ?? null,
        buttons: s.buttons ?? null,
        frames: s.frames ?? null,
        frame_ms: s.frame_ms ?? null,
        start: s.start || null,
        gemini_limit: cachedGeminiLimit,
        face: faceB64,
        source: isLocalFake() ? 'fake' : 'real',
        updated_at: Math.floor(Date.now() / 1000),
      };
      const hash = JSON.stringify({ ...pub, updated_at: 0 });
      if (hash !== lastStateHash || Date.now() - lastTalkPrune > 30000) {
        lastStateHash = hash;
        await fbReq('PUT', `devices/${DEVICE_ID}/state`, pub);
        await fbReq('PUT', `devices/${DEVICE_ID}/presence`, { online: true, at: pub.updated_at, via: 'bridge' });
      }
      if (talks && Date.now() - lastTalkPrune > 20000) {
        lastTalkPrune = Date.now();
        const talksObj = {};
        talks.slice(-40).forEach((t, i) => { talksObj[`t${t.at}_${i}`] = t; });
        await fbReq('PUT', `devices/${DEVICE_ID}/talks`, talksObj);
      }
    } catch (e) {
      try {
        await fbReq('PUT', `devices/${DEVICE_ID}/presence`, { online: false, at: Math.floor(Date.now() / 1000), via: 'bridge', why: 'rowlet unreachable' });
      } catch {}
    }
    await new Promise((r) => setTimeout(r, POLL_MS));
  }
}

// ------------------------------------------------------------------ SSE listener for commands
async function listenCommands() {
  for (;;) {
    try {
      const token = await ensureAuth();
      const res = await fetch(`${DB_URL}/devices/${DEVICE_ID}/cmds.json?auth=${encodeURIComponent(token)}`, {
        headers: { Accept: 'text/event-stream' },
        signal: AbortSignal.timeout(55000),
      });
      if (!res.ok || !res.body) throw new Error(`SSE status ${res.status}`);

      let eventName = '';
      let dataBuf = '';
      const decoder = new TextDecoder();
      let leftover = '';
      for await (const chunk of res.body) {
        leftover += decoder.decode(chunk, { stream: true });
        let idx;
        while ((idx = leftover.indexOf('\n')) >= 0) {
          const line = leftover.slice(0, idx).replace(/\r$/, '');
          leftover = leftover.slice(idx + 1);
          if (line.startsWith('event:')) eventName = line.slice(6).trim();
          else if (line.startsWith('data:')) dataBuf += line.slice(5).trim();
          else if (line === '') {
            if ((eventName === 'put' || eventName === 'patch') && dataBuf) {
              try {
                const payload = JSON.parse(dataBuf);
                await handleCmdEvent(payload.path, payload.data);
              } catch {}
            }
            eventName = '';
            dataBuf = '';
          }
        }
      }
    } catch (e) {
      await new Promise((r) => setTimeout(r, 2000));
    }
  }
}

async function handleCmdEvent(path, data) {
  if (!data) return;
  if (path === '/' && typeof data === 'object') {
    for (const [key, val] of Object.entries(data)) {
      if (val && typeof val === 'object') await processOneCmd(key, val);
    }
  } else if (path.startsWith('/') && !path.slice(1).includes('/')) {
    await processOneCmd(path.slice(1), data);
  }
}

async function rowletDirectActive() {
  try {
    const p = await fbReq('GET', `devices/${DEVICE_ID}/presence`);
    if (p && p.via === 'rowlet' && Math.floor(Date.now() / 1000) - Number(p.at || 0) < 180) {
      return true;
    }
  } catch {}
  return false;
}

async function processOneCmd(key, cmd) {
  // Yield immediately if Rowlet ESP32 itself is directly connected (within last 3 min)
  if (await rowletDirectActive()) {
    console.log(`Skipping cmd ${key}: Rowlet device itself is active (via=rowlet)`);
    return;
  }
  const ack = await executeCommand(cmd);
  try {
    await fbReq('PUT', `devices/${DEVICE_ID}/acks/${encodeURIComponent(key)}`, ack);
    // Clean up processed command promptly so cloud holds only recent commands
    await fbReq('DELETE', `devices/${DEVICE_ID}/cmds/${encodeURIComponent(key)}`);
  } catch (e) {
    console.warn('Failed to write ack / delete cmd:', e.message);
  }
}

// ------------------------------------------------------------------ Local pairing HTTP server (LAN only)
function startPairServer() {
  const server = http.createServer(async (req, res) => {
    const url = new URL(req.url, `http://${req.headers.host}`);
    if (url.pathname === '/pair/status' && req.method === 'GET') {
      const open = Date.now() < pairOpenUntil;
      res.writeHead(200, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify({
        open,
        paired: !!cfg.phoneUid,
        deviceId: DEVICE_ID,
        ...(open ? { apiKey: fb.apiKey } : {}),
      }));
      return;
    }
    if (url.pathname === '/pair' && req.method === 'POST') {
      if (Date.now() > pairOpenUntil) {
        res.writeHead(403, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ ok: false, why: 'pairing door is closed' }));
        return;
      }
      let body = '';
      for await (const chunk of req) body += chunk;
      try {
        const j = JSON.parse(body || '{}');
        const phoneUid = String(j.phoneUid || '').trim();
        if (!phoneUid || phoneUid.length < 10) {
          res.writeHead(400, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify({ ok: false, why: 'missing phoneUid' }));
          return;
        }
        await ensureAuth();
        // Rotate HMAC key on every new pairing so the previous phone cannot reuse the old key
        const newKey = makeKey();
        cfg.hmacKey = newKey;
        seenNonces.clear();
        await fbReq('PUT', `devices/${DEVICE_ID}/phone_uid`, phoneUid);
        cfg.phoneUid = phoneUid;
        saveJson(BRIDGE_FILE, cfg);
        res.writeHead(200, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({
          ok: true,
          deviceId: DEVICE_ID,
          hmacKey: newKey,
          databaseURL: DB_URL,
          apiKey: fb.apiKey,
          rowletUid,
        }));
        console.log(`Paired phone uid suffix ...${phoneUid.slice(-6)}`);
      } catch (e) {
        res.writeHead(500, { 'Content-Type': 'application/json' });
        res.end(JSON.stringify({ ok: false, why: String(e.message || e) }));
      }
      return;
    }
    res.writeHead(404);
    res.end('not found');
  });
  server.listen(PAIR_PORT, PAIR_HOST, () => {
    console.log(`Pairing server on http://${PAIR_HOST}:${PAIR_PORT} (rowlet=${ROWLET_HOST}, realActions=${ALLOW_REAL_ACTIONS})`);
  });
}

(async () => {
  await ensureAuth();
  startPairServer();
  publishStateLoop();
  publishGeminiLoop();
  listenCommands();
})();
