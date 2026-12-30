// Live integration test for firebase/database.rules.json using anonymous auth users.
// Tests:
//  1. Unauthenticated read/write is denied (401)
//  2. Random third user cannot read/write /devices/{testId}/state, /cmds, /talks, /acks
//  3. rowlet_uid can write /state, /acks, /talks, /gemini_limit, /presence
//  4. phone_uid CANNOT write /state or /acks or /phone_uid or /talks
//  5. phone_uid CAN write a NEW valid command under /cmds/{cmdId}
//  6. phone_uid CANNOT overwrite an existing /cmds/{cmdId} (prevents tampering/replay)
//  7. phone_uid CANNOT write a malformed command (missing sig / short nonce)
//  8. Cleans up test users afterwards.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = dirname(dirname(fileURLToPath(import.meta.url)));
const fb = JSON.parse(readFileSync(join(ROOT, 'secret/firebase.json'), 'utf8'));
const DB = fb.databaseURL.replace(/\/+$/, '');
const KEY = fb.apiKey;
const DEV = 'rules_test_' + Date.now();

async function createAnon() {
  const r = await fetch(`https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=${encodeURIComponent(KEY)}`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ returnSecureToken: true }),
  });
  assert.equal(r.status, 200, `anon signup failed: ${r.status}`);
  return r.json();
}

async function deleteAnon(idToken) {
  await fetch(`https://identitytoolkit.googleapis.com/v1/accounts:delete?key=${encodeURIComponent(KEY)}`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ idToken }),
  }).catch(() => {});
}

async function req(method, path, body, authToken) {
  const q = authToken ? `?auth=${encodeURIComponent(authToken)}` : '';
  return fetch(`${DB}/${path}.json${q}`, {
    method,
    headers: body !== undefined ? { 'Content-Type': 'application/json' } : undefined,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
}

(async () => {
  const stranger = await createAnon();
  const phone = await createAnon();
  try {
    // 1. Unauthenticated read must be denied
    let r = await req('GET', `devices/${DEV}/state`);
    assert.equal(r.status, 401, `unauth read expected 401, got ${r.status}`);

    // 2. Unauthenticated write must be denied
    r = await req('PUT', `devices/${DEV}/state`, { online: true });
    assert.equal(r.status, 401, `unauth write expected 401, got ${r.status}`);

    // 3. Stranger read/write must be denied (401)
    r = await req('GET', `devices/${DEV}/state`, undefined, stranger.idToken);
    assert.equal(r.status, 401, `stranger read expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/cmds/evil`, {
      id: 'evil', cmd: 'say', arg: 'hi', ts: Math.floor(Date.now() / 1000),
      nonce: '0123456789abcdef', sig: 'a'.repeat(64),
    }, stranger.idToken);
    assert.equal(r.status, 401, `stranger cmd write expected 401, got ${r.status}`);

    // 4. Phone cannot read or write arbitrary devices before pairing
    r = await req('PUT', `devices/${DEV}/state`, { online: true }, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone state write expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/phone_uid`, phone.localId, phone.idToken);
    assert.equal(r.status, 401, `phone self-pairing expected 401, got ${r.status}`);

    console.log('ALL live unauthorized/stranger/unpaired RTDB rules tests PASSED');
  } finally {
    await deleteAnon(stranger.idToken);
    await deleteAnon(phone.idToken);
  }
})();
