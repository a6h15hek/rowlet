import assert from 'node:assert/strict';
import { makeKey, makeNonce, signCommand, verifyCommand } from './sign.mjs';

const key = makeKey();
const wrongKey = makeKey();
const now = Math.floor(Date.now() / 1000);
const seen = new Map();

const base = {
  id: 'cmd-001',
  cmd: 'say',
  arg: 'Set the AC to 24 degrees',
  speak: false,
  ts: now,
  nonce: makeNonce(),
};
base.sig = signCommand(key, base);

// 1. Valid command succeeds
let r = verifyCommand(key, base, now, seen);
assert.equal(r.ok, true, `expected valid command to pass: ${r.why}`);
seen.set(base.nonce, Date.now());

// 2. Replayed nonce is rejected
r = verifyCommand(key, base, now, seen);
assert.equal(r.ok, false, 'replayed nonce must fail');
assert.match(r.why, /replay/i);

// 3. Wrong key signature is rejected
const badKeyCmd = { ...base, id: 'cmd-002', nonce: makeNonce() };
badKeyCmd.sig = signCommand(wrongKey, badKeyCmd);
r = verifyCommand(key, badKeyCmd, now, seen);
assert.equal(r.ok, false, 'wrong key must fail');
assert.match(r.why, /signature/i);

// 4. Tampered payload (arg changed) is rejected
const tampered = { ...base, id: 'cmd-003', nonce: makeNonce(), arg: 'Set the AC to 16 degrees' };
tampered.sig = base.sig;
r = verifyCommand(key, tampered, now, seen);
assert.equal(r.ok, false, 'tampered payload must fail');

// 5. Expired timestamp (90s old, > 60s window) is rejected
const old = { ...base, id: 'cmd-004', nonce: makeNonce(), ts: now - 90 };
old.sig = signCommand(key, old);
r = verifyCommand(key, old, now, seen);
assert.equal(r.ok, false, 'old timestamp must fail');
assert.match(r.why, /expired/i);

// 6. Future timestamp (90s ahead, > 60s window) is rejected
const future = { ...base, id: 'cmd-005', nonce: makeNonce(), ts: now + 90 };
future.sig = signCommand(key, future);
r = verifyCommand(key, future, now, seen);
assert.equal(r.ok, false, 'future timestamp must fail');

// 7. Short nonce is rejected
const shortNonce = { ...base, id: 'cmd-006', nonce: 'short' };
shortNonce.sig = signCommand(key, shortNonce);
r = verifyCommand(key, shortNonce, now, seen);
assert.equal(r.ok, false, 'short nonce must fail');

// 8. speak flag tampering is rejected
const speakTamper = { ...base, id: 'cmd-007', nonce: makeNonce(), speak: true };
speakTamper.sig = signCommand(key, { ...speakTamper, speak: false });
r = verifyCommand(key, speakTamper, now, seen);
assert.equal(r.ok, false, 'speak flag tampering must fail');

console.log('ALL 8 crypto/replay verification tests PASSED');
