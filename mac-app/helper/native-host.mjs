// Native messaging host bridging Chrome ("Rowlet Music" extension) to helper.mjs over private Unix socket music.sock.
// Uses Chrome's 4-byte little-endian length-prefixed JSON protocol on stdin/stdout. No open TCP ports.
import { createConnection } from 'node:net';
import { homedir } from 'node:os';
import { join } from 'node:path';

const DATA = process.env.ROWLET_DATA || join(homedir(), 'Library/Application Support/Rowlet');
const SOCK = join(DATA, 'music.sock');

function sendChrome(obj) {
  try {
    const body = Buffer.from(JSON.stringify(obj), 'utf8');
    if (body.length > 1024 * 1024) return;
    const head = Buffer.alloc(4);
    head.writeUInt32LE(body.length, 0);
    process.stdout.write(head);
    process.stdout.write(body);
  } catch {}
}

let sock = null;
let sockBuf = '';
let retryTimer = null;
let pending = [];
let closing = false;

let hasConnectedOnce = false;
function connect() {
  if (closing || sock) return;
  const c = createConnection(SOCK);
  sock = c;
  sockBuf = '';
  c.on('connect', () => {
    // On reconnect after a helper restart, ask Chrome for a fresh hello instead of replaying stale state events.
    if (hasConnectedOnce) {
      pending = [];
      sendChrome({ id: 0, cmd: 'hello' });
    } else {
      hasConnectedOnce = true;
      const q = pending;
      pending = [];
      for (const line of q) c.write(line);
    }
  });
  c.on('data', (chunk) => {
    sockBuf += chunk.toString('utf8');
    for (;;) {
      const idx = sockBuf.indexOf('\n');
      if (idx < 0) break;
      const line = sockBuf.slice(0, idx).trim();
      sockBuf = sockBuf.slice(idx + 1);
      if (!line) continue;
      try { sendChrome(JSON.parse(line)); } catch {}
    }
  });
  const drop = () => {
    if (sock !== c) return;
    sock = null;
    pending = [];
    c.destroy();
    if (!closing && !retryTimer) {
      retryTimer = setTimeout(() => { retryTimer = null; connect(); }, 1000);
      retryTimer.unref?.();
    }
  };
  c.on('error', drop);
  c.on('close', drop);
}

function forward(msg) {
  const line = JSON.stringify(msg) + '\n';
  if (sock && !sock.destroyed && sock.writable) {
    try { sock.write(line); return; } catch {}
  }
  pending.push(line);
  if (pending.length > 40) pending.shift();
  connect();
}

let inBuf = Buffer.alloc(0);
process.stdin.on('data', (chunk) => {
  inBuf = Buffer.concat([inBuf, chunk]);
  while (inBuf.length >= 4) {
    const len = inBuf.readUInt32LE(0);
    if (len > 1024 * 1024) { closing = true; process.exit(1); }
    if (inBuf.length < 4 + len) break;
    const raw = inBuf.subarray(4, 4 + len).toString('utf8');
    inBuf = inBuf.subarray(4 + len);
    try { forward(JSON.parse(raw)); } catch {}
  }
});

process.stdin.on('end', () => {
  closing = true;
  if (sock) sock.end();
  process.exit(0);
});
process.on('SIGTERM', () => { closing = true; if (sock) sock.end(); process.exit(0); });
connect();
