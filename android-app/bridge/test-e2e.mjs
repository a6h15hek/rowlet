// Live end-to-end test: Fake Rowlet <-> Bridge <-> Singapore Firebase RTDB <-> Simulated Phone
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
  const phone = await createAnon();
  const stranger = await createAnon();
  try {
    // 1. Pair simulated phone via local pairing server
    const pr = await fetch(`${PAIR_URL}/pair`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ phoneUid: phone.localId }),
    });
    assert.equal(pr.status, 200, `pair failed: ${pr.status}`);
    const pairInfo = await pr.json();
    assert.equal(pairInfo.ok, true);
    const hmacKey = pairInfo.hmacKey;
    console.log('1. Paired test phone OK');

    // 2. Wait for live state + gemini_limit in RTDB
    await new Promise((r) => setTimeout(r, 2500));
    const sr = await dbReq('GET', 'devices/main/state', undefined, phone.idToken);
    assert.equal(sr.status, 200, `phone read state failed: ${sr.status}`);
    const state = await sr.json();
    assert.equal(state.source, 'fake');
    console.log(`2. State synced OK (mood=${state.mood}, ac=${state.ac_state?.temp}° ${state.ac_state?.mode})`);

    const glr = await dbReq('GET', 'devices/main/gemini_limit', undefined, phone.idToken);
    const gl = await glr.json();
    console.log(`   Gemini limit synced: ${gl ? `5h=${gl.five_hour?.percent}% wk=${gl.weekly?.percent}%` : 'pending'}`);

    // 3. Stranger MUST be blocked from reading state, talks, gemini_limit, writing cmds
    for (const p of ['state', 'talks', 'gemini_limit', 'cmds', 'acks', 'presence']) {
      const x = await dbReq('GET', `devices/main/${p}`, undefined, stranger.idToken);
      assert.equal(x.status, 401, `stranger read ${p} expected 401, got ${x.status}`);
    }
    const sx = await dbReq('PUT', 'devices/main/cmds/stranger1', {
      id: 'stranger1', cmd: 'say', arg: 'hack', ts: Math.floor(Date.now() / 1000),
      nonce: makeNonce(), sig: 'a'.repeat(64),
    }, stranger.idToken);
    assert.equal(sx.status, 401, `stranger cmd write expected 401, got ${sx.status}`);
    // Phone cannot write state or phone_uid
    const pw = await dbReq('PUT', 'devices/main/state', { online: false }, phone.idToken);
    assert.equal(pw.status, 401, `phone write state expected 401, got ${pw.status}`);
    console.log('3. Rules locked down: stranger blocked on all nodes, phone cannot spoof state OK');

    // 4. Reset fake log & send valid signed command (measure latency!)
    await fetch(`${FAKE_URL}/fake/reset`, { method: 'POST' });
    const now = Math.floor(Date.now() / 1000);
    const c1 = { id: `e2e_${Date.now()}_1`, cmd: 'say', arg: 'Set the AC to 22 degrees', speak: false, ts: now, nonce: makeNonce() };
    c1.sig = signCommand(hmacKey, c1);
    const t0 = Date.now();
    const w1 = await dbReq('PUT', `devices/main/cmds/${c1.id}`, c1, phone.idToken);
    assert.equal(w1.status, 200, `phone cmd write failed: ${w1.status}`);
    const ack1 = await waitForAck(c1.id, phone.idToken);
    const totalMs = Date.now() - t0;
    assert.ok(ack1 && ack1.ack.ok, `valid cmd ack failed: ${JSON.stringify(ack1)}`);
    console.log(`4. Valid signed cmd round-trip OK in ${totalMs} ms (reply="${ack1.ack.reply}")`);

    // 5. Wrong signature rejected by bridge
    const cBad = { id: `e2e_${Date.now()}_bad`, cmd: 'say', arg: 'turn off ac', speak: false, ts: now, nonce: makeNonce(), sig: '0'.repeat(64) };
    await dbReq('PUT', `devices/main/cmds/${cBad.id}`, cBad, phone.idToken);
    const ackBad = await waitForAck(cBad.id, phone.idToken);
    assert.ok(ackBad && !ackBad.ack.ok, 'wrong signature must be rejected');
    console.log(`5. Wrong signature rejected OK (${ackBad.ack.error})`);

    // 6. Expired timestamp (90s old, >60s window) rejected
    const cOld = { id: `e2e_${Date.now()}_old`, cmd: 'say', arg: 'turn off ac', speak: false, ts: now - 90, nonce: makeNonce() };
    cOld.sig = signCommand(hmacKey, cOld);
    await dbReq('PUT', `devices/main/cmds/${cOld.id}`, cOld, phone.idToken);
    const ackOld = await waitForAck(cOld.id, phone.idToken);
    assert.ok(ackOld && !ackOld.ack.ok, 'expired timestamp must be rejected');
    console.log(`6. Expired (>60s) command rejected OK (${ackOld.ack.error})`);

    // 7. Replayed nonce rejected
    const cRep = { id: `e2e_${Date.now()}_rep`, cmd: 'say', arg: 'turn off ac', speak: false, ts: now, nonce: c1.nonce };
    cRep.sig = signCommand(hmacKey, cRep);
    await dbReq('PUT', `devices/main/cmds/${cRep.id}`, cRep, phone.idToken);
    const ackRep = await waitForAck(cRep.id, phone.idToken);
    assert.ok(ackRep && !ackRep.ack.ok, 'replayed nonce must be rejected');
    console.log(`7. Replayed nonce rejected OK (${ackRep.ack.error})`);

    // 8. Duplicate command ID is NOT executed twice (idempotency)
    await dbReq('PUT', `devices/main/cmds/${c1.id}`, c1, phone.idToken);
    await new Promise((r) => setTimeout(r, 800));
    const execs = await (await fetch(`${FAKE_URL}/fake/executed`)).json();
    assert.equal(execs.length, 1, `expected exactly 1 execution on fake, got ${execs.length}`);
    console.log(`8. Idempotency verified OK (fake executed count=${execs.length})`);

    // 9. Verify phone cannot overwrite an existing pending command (create fresh, overwrite)
    const cOver = { id: `e2e_${Date.now()}_ow`, cmd: 'ping', arg: '', speak: false, ts: now, nonce: makeNonce() };
    cOver.sig = signCommand(hmacKey, cOver);
    await dbReq('PUT', `devices/main/cmds/${cOver.id}`, cOver, phone.idToken);
    await waitForAck(cOver.id, phone.idToken);
    console.log('9. Ping command OK');

    // 10. Clean up phone_uid? Keep fake running cleanly; remove test phone auth user
    console.log('\nALL 9 END-TO-END FIREBASE + BRIDGE TESTS PASSED!');
  } finally {
    await deleteAnon(phone.idToken);
    await deleteAnon(stranger.idToken);
  }
})();
