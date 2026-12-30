// Phase 5 fault-injection & single-phone revocation test:
// Tests mid-command network drop (no double execution) and re-pairing revoking the old phone.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { makeNonce, signCommand } from './sign.mjs';

const ROOT = dirname(dirname(fileURLToPath(import.meta.url)));
const fb = JSON.parse(readFileSync(join(ROOT, 'secret/firebase.json'), 'utf8'));
const DB = fb.databaseURL.replace(/\/+$/, '');
const KEY = fb.apiKey;
const PAIR_URL = 'http://127.0.0.1:18088';
const FAKE_URL = 'http://127.0.0.1:18080';

async function createAnon() {
  const r = await fetch(`https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=${encodeURIComponent(KEY)}`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ returnSecureToken: true }),
  });
  assert.equal(r.status, 200);
  return r.json();
}
async function deleteAnon(idToken) {
  await fetch(`https://identitytoolkit.googleapis.com/v1/accounts:delete?key=${encodeURIComponent(KEY)}`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ idToken }),
  }).catch(() => {});
}
async function dbReq(method, path, body, auth) {
  const q = auth ? `?auth=${encodeURIComponent(auth)}` : '';
  return fetch(`${DB}/${path}.json${q}`, {
    method,
    headers: body !== undefined ? { 'Content-Type': 'application/json' } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
}
async function waitForAck(cmdId, token, timeoutMs = 8000) {
  const t0 = Date.now();
  while (Date.now() - t0 < timeoutMs) {
    const r = await dbReq('GET', `devices/main/acks/${cmdId}`, undefined, token);
    if (r.ok) {
      const j = await r.json();
      if (j) return { ack: j, ms: Date.now() - t0 };
    }
    await new Promise((r) => setTimeout(r, 80));
  }
  return null;
}

(async () => {
  const phoneA = await createAnon();
  const phoneB = await createAnon();
  try {
    // 1. Pair phone A
    let pr = await fetch(`${PAIR_URL}/pair`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phoneUid: phoneA.localId }),
    });
    assert.equal(pr.status, 200);
    const pairA = await pr.json();
    assert.equal(pairA.ok, true);
    console.log('1. Paired phone A OK');

    // 2. Verify phone A can read state & cannot spoof phone_cmds
    let sr = await dbReq('GET', 'devices/main/state', undefined, phoneA.idToken);
    assert.equal(sr.status, 200);
    const spoofPhoneCmd = await dbReq('PUT', 'devices/main/phone_cmds/spoof1', { cmd: 'ring', ts: Math.floor(Date.now() / 1000) }, phoneA.idToken);
    assert.equal(spoofPhoneCmd.status, 401, `phone must not write phone_cmds, got ${spoofPhoneCmd.status}`);
    console.log('2. phone_cmds spoof blocked for phone A OK');

    // 3. Inject mid-command drop on fake server, send signed command once
    await fetch(`${FAKE_URL}/fake/reset`, { method: 'POST' });
    await fetch(`${FAKE_URL}/fake/state`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ dropNext: true }),
    });
    const now = Math.floor(Date.now() / 1000);
    const cDrop = { id: `drop_${Date.now()}`, cmd: 'say', arg: 'Set the AC to 23 degrees', speak: false, ts: now, nonce: makeNonce() };
    cDrop.sig = signCommand(pairA.hmacKey, cDrop);
    await dbReq('PUT', `devices/main/cmds/${cDrop.id}`, cDrop, phoneA.idToken);
    const ackDrop = await waitForAck(cDrop.id, phoneA.idToken);
    assert.ok(ackDrop, 'dropped command must receive an ack (never hang forever)');
    // Re-send exact same command ID — must NOT execute a second time
    await dbReq('PUT', `devices/main/cmds/${cDrop.id}`, cDrop, phoneA.idToken);
    await new Promise((r) => setTimeout(r, 700));
    const execs = await (await fetch(`${FAKE_URL}/fake/executed`)).json();
    assert.ok(execs.length <= 1, `dropped/retried command executed ${execs.length} times (must be <= 1)`);
    console.log(`3. Mid-command drop handled safely (ack.ok=${ackDrop.ack.ok}, executed=${execs.length}) OK`);

    // 4. Verify Rowlet/fake recovers cleanly on next command
    const cNext = { id: `rec_${Date.now()}`, cmd: 'ping', arg: '', speak: false, ts: now + 1, nonce: makeNonce() };
    cNext.sig = signCommand(pairA.hmacKey, cNext);
    await dbReq('PUT', `devices/main/cmds/${cNext.id}`, cNext, phoneA.idToken);
    const ackNext = await waitForAck(cNext.id, phoneA.idToken);
    assert.ok(ackNext && ackNext.ack.ok, 'bridge must recover on next command');
    console.log(`4. Recovery after drop OK (${ackNext.ms} ms)`);

    // 5. Pair phone B -> phone A MUST lose access immediately
    pr = await fetch(`${PAIR_URL}/pair`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phoneUid: phoneB.localId }),
    });
    assert.equal(pr.status, 200);
    const pairB = await pr.json();
    assert.equal(pairB.ok, true);
    assert.ok(pairB.hmacKey !== pairA.hmacKey, 're-pairing must rotate HMAC key');

    const oldRead = await dbReq('GET', 'devices/main/state', undefined, phoneA.idToken);
    assert.equal(oldRead.status, 401, `old phone A must be revoked (401), got ${oldRead.status}`);
    const newRead = await dbReq('GET', 'devices/main/state', undefined, phoneB.idToken);
    assert.equal(newRead.status, 200, `new phone B must have access (200), got ${newRead.status}`);
    const oldCmd = await dbReq('PUT', `devices/main/cmds/rev_${Date.now()}`, {
      id: 'rev', cmd: 'ping', arg: '', speak: false, ts: now + 2, nonce: makeNonce(), sig: 'a'.repeat(64),
    }, phoneA.idToken);
    assert.equal(oldCmd.status, 401, `old phone A command write must be 401, got ${oldCmd.status}`);
    console.log('5. Re-pairing rotated HMAC key and revoked old phone A immediately OK');

    console.log('\nALL 5 FAULT & REVOCATION TESTS PASSED!');
  } finally {
    await deleteAnon(phoneA.idToken);
    await deleteAnon(phoneB.idToken);
  }
})();
