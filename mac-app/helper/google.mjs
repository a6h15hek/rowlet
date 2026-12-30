// Google's terminal app (Antigravity CLI, "agy"), the successor of the Gemini CLI for personal accounts: where it is, and how much of its limit is left
import { execFile } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';
export const find = (first) => [first, '/opt/homebrew/bin/agy', join(homedir(), '.local/bin/agy'), '/usr/local/bin/agy'].find((x) => x && existsSync(x)) || '';
/// the limits, one entry for each group of models that share one: { about: which models, left: 0 to 1, until: Date }. null: not known (no internet, not signed in)
export const limits = (program) => new Promise((r) => execFile(program, ['usage', '--json'], { timeout: 30000 }, (e, s) => { try { const l = JSON.parse(s).command.data.groups.filter((g) => g.buckets?.length).map((g) => { const b = [...g.buckets].sort((a, c) => a.remaining_fraction - c.remaining_fraction)[0]; return { about: `${g.name || ''} ${g.description || ''}`, left: b.remaining_fraction, until: new Date(b.reset_time), parts: g.buckets.map((x) => ({ time: x.window || '', left: x.remaining_fraction, until: new Date(x.reset_time) })) }; }); r(l.length ? l : null); } catch { r(null); } }));
/// compact quota object for Rowlet (percent and unix seconds). Leaves out any bucket that is not known.
export function geminiQuota(groups, nowMs = Date.now()) {
  if (!Array.isArray(groups) || !groups.length) return null;
  const g = groups[0]; if (!Array.isArray(g?.parts)) return null;
  const out = { at: Math.floor(nowMs / 1000) };
  for (const p of g.parts) {
    const pct = Math.max(0, Math.min(100, Math.round(Number(p.left) * 100)));
    const reset = p.until instanceof Date && Number.isFinite(p.until.getTime()) ? Math.floor(p.until.getTime() / 1000) : 0;
    if (!Number.isFinite(pct) || !reset) continue;
    if (/5h|five|hour/i.test(p.time)) out.h5 = { left: pct, reset };
    else if (/week/i.test(p.time)) out.week = { left: pct, reset };
  }
  return out.h5 || out.week ? out : null;
}
/// Gemini as a whole: the group that has most left
export const limit = async (program) => (await limits(program))?.sort((a, b) => b.left - a.left)[0] || null;
// Which model does a wish get? The person's rule: only Medium and High. High when it has to think, Medium for music and small steps. When less than a third of the limit is left, Medium for everything.
// Low only at the very end, when less than a tenth is left, so that the rest lasts longer. Models that share no limit take over from each other.
// Rowlet itself talks with Google with its own key, and that has its own limit: what happens here does not touch it.
const HARD = /\b(compare|difference|research|find out|look up|explain|why|how (?:does|do|can|to)|summar\w+|plan|best|cheap\w*|recommend|review\w*|write|calculate|analy\w+|figure out|check (?:if|whether)|organi\w+|sort|rename|convert|code|script|debug|fix|repair|several|all (?:my|the)|and then|after that)\b/i, SMALL = /\b(play|pause|resume|next|previous|music|songs?|videos?|youtube|louder|quieter|volume|stop)\b/i;
export const hard = (wish) => wish.split(/\s+/).length > 22 || (HARD.test(wish) && !SMALL.test(wish));
const FAMILIES = { quick: ['gemini-4-hydrogen', 'gemini-helium'], strong: ['gemini-helium', 'gemini-4-hydrogen'] };
export function choose(wish, groups) {
  const left = (f) => { const name = f.split('-').pop(), g = groups?.find((x) => new RegExp(name, 'i').test(x.about)) || (groups?.length === 1 ? groups[0] : null); return g ? g.left : 1; }, think = hard(wish), order = FAMILIES[think ? 'strong' : 'quick'];
  const f = order.find((x) => left(x) > 0.10) || [...order].sort((a, b) => left(b) - left(a))[0], n = left(f); return { model: `${f}-${n <= 0.10 ? 'low' : think && n > 0.33 ? 'high' : 'medium'}`, left: n, think };
}
/// what the person chose on Google's own screen (agy, then /config): it is only read here
export const chosen = () => { try { return JSON.parse(readFileSync(join(homedir(), '.gemini/antigravity-cli/settings.json'), 'utf8')); } catch { return {}; } };
