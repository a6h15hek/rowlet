// Test suite for firebase/database.rules.json:
//   A) Local structural & semantic checks for all rules (including new `notes` and `config` nodes).
//      Run offline with: node firebase/test-rules.mjs --local
//   B) Live unauthorized/stranger/unpaired RTDB tests (default when not --local).
//      NOTE: Does NOT deploy rules online.
//      Tests:
//       1. Unauthenticated read/write is denied (401) for state, notes, config
//       2. Random third user cannot read/write state, cmds, notes, config
//       3. Unpaired phone cannot write state, notes, config, or phone_uid
//       4. Cleans up temporary anonymous users afterwards.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const FIREBASE_DIR = dirname(fileURLToPath(import.meta.url));
const ROOT = dirname(FIREBASE_DIR);
const RULES_PATH = join(FIREBASE_DIR, 'database.rules.json');

function verifyRulesLocally() {
  const raw = readFileSync(RULES_PATH, 'utf8');
  const doc = JSON.parse(raw);
  assert.equal(doc.rules['.read'], false, 'root .read must be false');
  assert.equal(doc.rules['.write'], false, 'root .write must be false');

  const dev = doc.rules.devices?.$deviceId;
  assert.ok(dev, 'devices/$deviceId rules must exist');

  // Existing nodes remain protected
  for (const k of ['state', 'talks', 'cmds', 'acks', 'presence', 'gemini_limit', 'notes', 'config', 'update']) {
    assert.ok(dev[k], `node ${k} must exist`);
  }

  // notes: only rowlet_uid writes, rowlet_uid & phone_uid read, indexed on 'at', strict $noteId validate
  const notes = dev.notes;
  assert.ok(notes['.read'].includes('rowlet_uid') && notes['.read'].includes('phone_uid'), 'notes .read must allow only rowlet and phone');
  assert.ok(notes['.write'].includes('rowlet_uid') && !notes['.write'].includes('phone_uid'), 'notes .write must allow only rowlet');
  assert.deepEqual(notes['.indexOn'], ['at'], 'notes must index on at for hourly pruning');
  const nv = notes.$noteId['.validate'];
  assert.ok(nv.includes('newData.val() === null'), 'notes must allow deletion');
  assert.ok(nv.includes("'at', 'kind', 'text'"), 'notes must require at, kind, text');
  assert.ok(nv.includes('length <= 200'), 'notes text must be <= 200 chars');
  for (const kind of ['ear', 'heard', 'said', 'action', 'timer', 'mac', 'error', 'start']) {
    assert.ok(nv.includes(kind), `notes kind regex must include ${kind}`);
  }
  const kindRe = nv.match(/\/\^\(([^)]+)\)\$\//);
  assert.ok(kindRe, 'notes kind regex must be present');
  const re = new RegExp(`^(${kindRe[1]})$`);
  assert.equal(re.test('ear'), true);
  assert.equal(re.test('start'), true);
  assert.equal(re.test('secret'), false);
  assert.equal(re.test(''), false);

  // config: only phone_uid writes, rowlet_uid & phone_uid read, validates version/at/values/sig(64)/rules(<=16384)
  const cfg = dev.config;
  assert.ok(cfg['.read'].includes('rowlet_uid') && cfg['.read'].includes('phone_uid'), 'config .read must allow only rowlet and phone');
  assert.ok(cfg['.write'].includes('phone_uid') && !cfg['.write'].includes('rowlet_uid'), 'config .write must allow only phone');
  const cv = cfg['.validate'];
  assert.ok(cv.includes("'version', 'at', 'values', 'sig'"), 'config must require version, at, values, sig');
  assert.ok(cv.includes("child('version').val() >= 1"), 'config version must be >= 1');
  assert.ok(cv.includes("child('sig').val().length === 64"), 'config sig must be 64 chars');
  assert.ok(cv.includes('length <= 16384'), 'config rules must be <= 16384 chars');
  assert.ok(cv.includes('length <= 200'), 'config note must be <= 200 chars');

  // update: meta readable by rowlet & phone (not writable); pieces readable ONLY by rowlet & deletable only (null)
  const upd = dev.update;
  assert.ok(upd.meta && upd.pieces, 'update must have meta and pieces');
  assert.ok(upd.meta['.read'].includes('rowlet_uid') && upd.meta['.read'].includes('phone_uid'), 'update.meta readable by rowlet and phone');
  assert.equal(upd.meta['.write'], false, 'update.meta must not be writable by clients');
  assert.ok(upd.pieces['.read'].includes('rowlet_uid') && !upd.pieces['.read'].includes('phone_uid'), 'update.pieces must be readable ONLY by rowlet_uid');
  assert.ok(upd.pieces['.write'].includes('rowlet_uid') && upd.pieces['.write'].includes('newData.val() === null'), 'update.pieces writable only by rowlet_uid for deletion');
  assert.ok(!upd.pieces['.write'].includes('phone_uid'), 'phone_uid must not write update.pieces');

  // Ensure every node under devices/$deviceId requires auth != null on .read and .write
  for (const [name, node] of Object.entries(dev)) {
    if (typeof node['.read'] === 'string') assert.ok(node['.read'].includes('auth != null'), `${name}.read must require auth`);
    if (typeof node['.write'] === 'string') assert.ok(node['.write'].includes('auth != null'), `${name}.write must require auth`);
  }

  console.log('ALL local database.rules.json checks (incl. notes, config & update) PASSED');
}

async function verifyLive() {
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

  const stranger = await createAnon();
  const phone = await createAnon();
  try {
    // 1. Unauthenticated read/write denied (state, notes, config, update/meta, update/pieces)
    for (const node of ['state', 'notes', 'config', 'update/meta', 'update/pieces']) {
      let r = await req('GET', `devices/${DEV}/${node}`);
      assert.equal(r.status, 401, `unauth GET ${node} expected 401, got ${r.status}`);
      r = await req('PUT', `devices/${DEV}/${node}`, { x: 1 });
      assert.equal(r.status, 401, `unauth PUT ${node} expected 401, got ${r.status}`);
    }

    // 2. Stranger read/write denied (state, cmds, notes, config, update/meta, update/pieces)
    for (const node of ['state', 'notes', 'config', 'update/meta', 'update/pieces']) {
      let r = await req('GET', `devices/${DEV}/${node}`, undefined, stranger.idToken);
      assert.equal(r.status, 401, `stranger GET ${node} expected 401, got ${r.status}`);
    }
    let r = await req('PUT', `devices/${DEV}/notes/n1_0`, {
      at: Math.floor(Date.now() / 1000), kind: 'ear', text: 'evil',
    }, stranger.idToken);
    assert.equal(r.status, 401, `stranger PUT notes expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/config`, {
      version: 1, at: Math.floor(Date.now() / 1000), values: { weak_per_hour: 10 }, sig: 'a'.repeat(64),
    }, stranger.idToken);
    assert.equal(r.status, 401, `stranger PUT config expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/cmds/evil`, {
      id: 'evil', cmd: 'say', arg: 'hi', ts: Math.floor(Date.now() / 1000),
      nonce: '0123456789abcdef', sig: 'a'.repeat(64),
    }, stranger.idToken);
    assert.equal(r.status, 401, `stranger cmd write expected 401, got ${r.status}`);

    // 3. Unpaired phone cannot read/write state, notes, config, or self-pair
    r = await req('PUT', `devices/${DEV}/state`, { online: true }, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone state write expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/notes/n1_0`, {
      at: Math.floor(Date.now() / 1000), kind: 'ear', text: 'spoof',
    }, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone notes write expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/config`, {
      version: 1, at: Math.floor(Date.now() / 1000), values: { weak_per_hour: 10 }, sig: 'a'.repeat(64),
    }, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone config write expected 401, got ${r.status}`);
    r = await req('GET', `devices/${DEV}/update/pieces`, undefined, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone update/pieces read expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/update/meta`, { version: 2 }, phone.idToken);
    assert.equal(r.status, 401, `unpaired phone update/meta write expected 401, got ${r.status}`);
    r = await req('PUT', `devices/${DEV}/phone_uid`, phone.localId, phone.idToken);
    assert.equal(r.status, 401, `phone self-pairing expected 401, got ${r.status}`);

    console.log('ALL live unauthorized/stranger/unpaired RTDB rules tests PASSED');
  } finally {
    await deleteAnon(stranger.idToken);
    await deleteAnon(phone.idToken);
  }
}

verifyRulesLocally();
if (!process.argv.includes('--local')) {
  await verifyLive();
}
