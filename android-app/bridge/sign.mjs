// Shared crypto & validation helpers matching ../rowlet-program/components/rowlet/sign.h
import { createHmac, randomBytes, timingSafeEqual } from 'node:crypto';

export function signHmac(key, text) {
  return createHmac('sha256', key).update(text, 'utf8').digest('hex');
}

export function sameSign(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string') return false;
  if (a.length !== b.length || a.length !== 64) return false;
  return timingSafeEqual(Buffer.from(a, 'utf8'), Buffer.from(b, 'utf8'));
}

export function makeKey() {
  return randomBytes(32).toString('hex');
}

export function makeNonce() {
  return randomBytes(16).toString('hex');
}

export function canonicalCommand(c) {
  const speak = c.speak ? '1' : '0';
  const arg = c.arg == null ? '' : String(c.arg);
  return `cmd|${c.id}|${c.ts}|${c.nonce}|${speak}|${c.cmd}|${arg}`;
}

export function signCommand(key, c) {
  return signHmac(key, canonicalCommand(c));
}

export function verifyCommand(key, c, nowSec, seenNonces, maxSkewSec = 60) {
  if (!c || typeof c !== 'object') return { ok: false, why: 'invalid command object' };
  if (typeof c.id !== 'string' || !c.id || c.id.length > 80) return { ok: false, why: 'bad id' };
  if (typeof c.cmd !== 'string' || !c.cmd || c.cmd.length > 40) return { ok: false, why: 'bad cmd' };
  if (typeof c.ts !== 'number' || !Number.isFinite(c.ts)) return { ok: false, why: 'bad timestamp' };
  if (typeof c.nonce !== 'string' || c.nonce.length < 16 || c.nonce.length > 128) return { ok: false, why: 'bad nonce' };
  if (typeof c.sig !== 'string' || c.sig.length !== 64) return { ok: false, why: 'bad signature length' };

  const skew = Math.abs(nowSec - c.ts);
  if (skew > maxSkewSec) return { ok: false, why: `expired or future timestamp (skew ${Math.round(skew)}s)` };

  if (seenNonces.has(c.nonce)) return { ok: false, why: 'replayed nonce' };

  const expected = signCommand(key, c);
  if (!sameSign(c.sig, expected)) return { ok: false, why: 'wrong signature' };

  return { ok: true };
}
