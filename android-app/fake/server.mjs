// Fake Rowlet HTTP server for safe testing without touching real devices.
// Implements the real Rowlet HTTP API (/state, /screen, /codes, /do)
// plus extended Phase-5 state fields and fault-injection controls (/fake/*).
import http from 'node:http';
import { existsSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const EXAMPLE_FACE_BIN = join(HERE, '../app/src/main/assets/example_face.bin');
const FACE_ALL = existsSync(EXAMPLE_FACE_BIN) ? readFileSync(EXAMPLE_FACE_BIN) : null;
const FACE_SNAPSHOT_SIZE = 860;
let faceIndex = 0;

function currentFaceBytes() {
  if (!FACE_ALL || FACE_ALL.length < FACE_SNAPSHOT_SIZE) return null;
  const count = Math.floor(FACE_ALL.length / FACE_SNAPSHOT_SIZE);
  const idx = ((faceIndex % count) + count) % count;
  return FACE_ALL.subarray(idx * FACE_SNAPSHOT_SIZE, (idx + 1) * FACE_SNAPSHOT_SIZE);
}

const PORT = Number(process.env.FAKE_PORT || 18080);
const HOST = process.env.FAKE_HOST || '127.0.0.1';
const EXTENDED = process.env.FAKE_EXTENDED !== '0';

const CODES = [
  'THEATRE|power|TOGGLE',
  'THEATRE|mute|MUTE',
  'THEATRE|pair|!PAIR',
  'THEATRE|input|!INPUT',
  'THEATRE|volume up|+1',
  'THEATRE|volume down|-1',
  'THEATRE|previous|!PREVIOUS',
  'THEATRE|play / pause|!PLAY',
  'THEATRE|next|!NEXT',
  'THEATRE|music|MUSIC',
  'THEATRE|news|NEWS',
  'THEATRE|movie|MOVIE',
  'THEATRE|treble up|!TREBLE +',
  'THEATRE|treble down|!TREBLE -',
  'THEATRE|3D|3D',
  'THEATRE|bass up|!BASS +',
  'THEATRE|bass down|!BASS -',
];

const startedAt = Date.now();
const state = {
  online: true,
  rssi: -46,
  phase: 0,
  mood: 'idle',
  model: '3.8-LIVE',
  line: false,
  volume: 70,
  muted: false,
  silent: false,
  speakFromPhone: true,
  lastHeard: 'Set the AC to 24 degrees',
  lastSaid: 'Done, the AC is set to 24 degrees on cool.',
  ac: { on: true, temp: 24, mode: 'cool', fan: 'auto', sure: 'sure', known: true },
  theatre: { on: true, volume: 18, steps: 30, muted: false, source: 'TV', viaMac: true, sure: 'sure', known: true },
  music: { playing: true, title: 'Midnight City | M83 — Hurry Up, We Are Dreaming', volume: 55, known: true },
  mac: { known: true, online: true, busy: false, worker: 'gemini', step: 'Idle, ready for tasks' },
  answers: {
    choice: 'auto',
    now: 'gemini-3.8-live',
    models: [
      { id: 'gemini-4-live', tag: '4-LIVE', free: true, until: 0, today: 12 },
      { id: 'gemini-3.8-live', tag: '3.8-LIVE', free: true, until: 0, today: 37 },
      { id: 'gemini-3.1-flash-live-preview', tag: '3.1-LIVE', free: false, until: Math.floor(Date.now() / 1000) + 1800, today: 5 },
    ],
  },
  gemini_limit: {
    updated_at: Math.floor(Date.now() / 1000) - 60,
    five_hour: { remaining: 0.66, percent: 66, reset_time: new Date(Date.now() + 9000 * 1000).toISOString().slice(0, 19) + 'Z', description: '2h 30m' },
    weekly: { remaining: 0.72, percent: 72, reset_time: new Date(Date.now() + 5 * 86400 * 1000).toISOString().slice(0, 19) + 'Z', description: '5d' },
  },
  timers: [
    { id: 1, label: 'Tea', name: 'Tea', kind: 'alarm', device: '', goal: '', words: 'Alarm', why: '', ringing: false, endsAt: Date.now() + 245000 },
    { id: 2, label: 'AC off', name: 'Bedtime AC', kind: 'device', device: 'AC', goal: 'off', words: 'Turns AC off', why: 'user', ringing: false, endsAt: Date.now() + 1800000 },
  ],
  notes_queued: 0,
  notes: [
    { id: 'n1', at: Math.floor(Date.now() / 1000) - 320, kind: 'start', text: 'Rowlet started (program)' },
    { id: 'n2', at: Math.floor(Date.now() / 1000) - 185, kind: 'ear', text: 'ear 2 skipped: weak hit rate limit' },
    { id: 'n3', at: Math.floor(Date.now() / 1000) - 120, kind: 'heard', text: 'Set the AC to 24 degrees' },
    { id: 'n4', at: Math.floor(Date.now() / 1000) - 119, kind: 'said', text: 'Done, the AC is set to 24 degrees on cool.', ms: 310 },
    { id: 'n5', at: Math.floor(Date.now() / 1000) - 45, kind: 'mac', text: 'Music volume updated to 55%' },
  ],
  config: {
    version: 0,
    normal: true,
    trial: false,
    bad_talks: 0,
    rolled_back: 0,
    ear1: 0.75,
    ear2: 0.93,
    weak: 0.50,
    weak_per_hour: 20,
    weak_gap_s: 8,
    last_error: '',
  },
  update: {
    running: 1,
    available: true,
    version: 2,
    note: 'Faster wake word and alarm stop',
    size: 1480000,
    state: 'available',
    progress: 0,
    pieces_done: 0,
    pieces_total: 120,
    rollback_pending: false,
    blocked: 0,
    last_error: '',
  },
  talks: [
    { at: Math.floor(Date.now() / 1000) - 420, heard: 'How warm is it outside?', did: 'weather', said: 'It is 27 degrees and clear.' },
    { at: Math.floor(Date.now() / 1000) - 180, heard: 'Play something calm', did: 'mac: music', said: 'Playing Midnight City on your Mac.' },
    { at: Math.floor(Date.now() / 1000) - 60, heard: 'Set the AC to 24 degrees', did: 'ac: cool 24', said: 'Done, the AC is set to 24 degrees on cool.' },
  ],
  // fault injection
  delayMs: 0,
  failNext: 0,
  dropNext: false,
  extended: EXTENDED,
  ringPhoneAt: 0,
  executed: [],
};

function prunedTimers() {
  const now = Date.now();
  state.timers = state.timers.filter((t) => t.ringing || t.endsAt > now);
  return state.timers.map((t) => ({
    id: t.id,
    name: t.name || t.label || 'Timer',
    label: t.label || t.name || 'Timer',
    kind: t.kind || (t.device ? 'device' : 'alarm'),
    device: t.device || '',
    goal: t.goal || '',
    words: t.words || (t.device ? `${t.device} ${t.goal}` : 'Alarm'),
    why: t.why || '',
    ringing: Boolean(t.ringing),
    remaining_s: t.ringing ? 0 : Math.max(0, Math.ceil((t.endsAt - now) / 1000)),
    end: Math.floor(t.endsAt / 1000),
  }));
}

function prunedNotes() {
  const cutoff = Math.floor(Date.now() / 1000) - 3600;
  state.notes = state.notes.filter((n) => n.at >= cutoff);
  return state.notes;
}

function prunedTalks() {
  const cutoff = Math.floor(Date.now() / 1000) - 3600;
  state.talks = state.talks.filter((t) => t.at >= cutoff);
  return state.talks;
}

function buildState() {
  const base = {
    rowlet: 1,
    up: Math.floor((Date.now() - startedAt) / 1000),
    key: 53,
    online: state.online,
    rssi: state.rssi,
    phase: state.phase,
    mood: state.mood,
    model: state.model,
    line: state.line,
    volume: state.volume,
    level: state.muted ? 0 : 48.5,
    quiet: 46.2,
    own: 0.0,
    speaking: state.phase === 3 ? 1 : 0,
    sound_us: 1420,
    parts: [300, 900, 35],
    late: 0,
    lost: 0,
    clipped: 0,
    echo: 42,
    frames: Math.floor((Date.now() - startedAt) / 40),
    frame_ms: 14,
    pause: 120,
    ram: 110487,
    ram_low: 39988,
    block: 47104,
    psram: 2866592,
    buttons: CODES.length,
    ac: [1, 1],
    stacks: [5888, 7656, 3340],
    start: 'program',
    own_top: 118,
    leak: 0,
    last: {
      model: 'gemini-3.8-live',
      line_ready_ms: 5,
      spoken_ms: 1800,
      sent_ms: 12,
      action_ms: 420,
      first_sound_ms: 950,
      heard: state.lastHeard,
      said: state.lastSaid,
    },
  };
  if (state.extended) {
    base.muted = state.muted;
    base.silent = state.silent;
    base.ac_state = state.ac;
    base.theatre = state.theatre;
    base.music = state.music;
    base.mac = state.mac;
    base.answers = state.answers;
    base.gemini_limit = state.gemini_limit;
    if (state.ringPhoneAt > 0) base.ring_phone_at = state.ringPhoneAt;
    base.timers = prunedTimers();
    base.talks = prunedTalks();
    base.notes = prunedNotes();
    base.notes_queued = state.notes_queued;
    base.config = state.config;
    if (state.update) base.update = state.update;
    const fb = currentFaceBytes();
    if (fb) base.face = fb.toString('base64');
  }
  return base;
}

// Generate a simple 128x64 OLED frame (1024 bytes, 8 vertical pixels/byte, LSB on top)
function buildScreen() {
  const buf = Buffer.alloc(1024);
  const dot = (x, y) => {
    if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
    buf[x + (y >> 3) * 128] |= 1 << (y & 7);
  };
  const rbox = (cx, cy, w, h, r) => {
    for (let y = Math.floor(cy - h / 2); y <= Math.ceil(cy + h / 2); y++) {
      for (let x = Math.floor(cx - w / 2); x <= Math.ceil(cx + w / 2); x++) {
        const dx = Math.max(0, Math.abs(x - cx) - (w / 2 - r));
        const dy = Math.max(0, Math.abs(y - cy) - (h / 2 - r));
        if (dx * dx + dy * dy <= r * r) dot(x, y);
      }
    }
  };
  if (state.mood === 'asleep') {
    for (let i = 0; i < 22; i++) { dot(33 + i, 33 + Math.round(3 * Math.sin(Math.PI * i / 21))); dot(73 + i, 33 + Math.round(3 * Math.sin(Math.PI * i / 21))); }
  } else {
    const h = state.mood === 'muted' ? 16 : 34;
    rbox(44, 31, 24, h, 7);
    rbox(84, 31, 24, h, 7);
  }
  return buf;
}

function handleSay(text) {
  const lower = text.toLowerCase();
  state.lastHeard = text;
  let did = 'chat';
  let said = `Got it: "${text}" (simulated).`;

  const tempMatch = /\b(?:ac|air\s*conditioner|temp(?:erature)?)\b.*?\b(1[6-9]|2[0-9]|30)\b/.exec(lower);
  if (/\b(?:ac|air\s*conditioner)\b/.test(lower) && /\b(off|stop|shut)\b/.test(lower)) {
    state.ac.on = false; did = 'ac: off'; said = 'Done, the AC is turned off.';
  } else if (/\b(?:ac|air\s*conditioner)\b/.test(lower) && /\bon\b/.test(lower) && !tempMatch) {
    state.ac.on = true; did = 'ac: on'; said = `Done, the AC is on at ${state.ac.temp} degrees.`;
  } else if (tempMatch) {
    state.ac.on = true; state.ac.temp = Number(tempMatch[1]);
    did = `ac: ${state.ac.mode} ${state.ac.temp}`; said = `Done, set the AC to ${state.ac.temp} degrees.`;
  } else if (/\bmode\b.*\b(cool|dry|fan|auto|heat)\b/.exec(lower)) {
    const m = /\b(cool|dry|fan|auto|heat)\b/.exec(lower)[1];
    state.ac.mode = m; state.ac.on = true; did = `ac: mode ${m}`; said = `AC mode set to ${m}.`;
  } else if (/\bfan\b.*\b(auto|[1-5]|low|medium|high)\b/.exec(lower)) {
    const f = /\b(auto|[1-5]|low|medium|high)\b/.exec(lower)[1];
    state.ac.fan = f === 'low' ? '2' : f === 'medium' ? '3' : f === 'high' ? '5' : f;
    did = `ac: fan ${state.ac.fan}`; said = `AC fan set to ${state.ac.fan}.`;
  } else if (/\btimer\b.*\b(\d+)\s*(s|sec|second|m|min|minute|h|hr|hour)/i.exec(lower)) {
    const m = /\b(\d+)\s*(s|sec|second|m|min|minute|h|hr|hour)/i.exec(lower);
    const mult = m[2].startsWith('h') ? 3600000 : m[2].startsWith('m') ? 60000 : 1000;
    const ms = Number(m[1]) * mult;
    const id = Math.floor(Date.now() % 100000);
    state.timers.push({ id, label: 'Timer', endsAt: Date.now() + ms });
    did = `timer: +${m[1]}${m[2][0]}`; said = `Timer set for ${m[1]} ${m[2]}.`;
  } else if (/\bcancel\b.*\btimer\b/.test(lower)) {
    const idMatch = /\b(\d+)\b/.exec(lower);
    if (idMatch) state.timers = state.timers.filter((t) => t.id !== Number(idMatch[1]));
    else state.timers = [];
    did = 'timer: cancel'; said = 'Timer cancelled.';
  } else if (/\b(play|resume)\b/.test(lower)) {
    state.music.playing = true; did = 'mac: play'; said = `Playing ${state.music.title}.`;
  } else if (/\b(pause|stop music)\b/.test(lower)) {
    state.music.playing = false; did = 'mac: pause'; said = 'Music paused.';
  } else if (/\bnext\b/.test(lower)) {
    state.music.title = 'Resonance — HOME'; state.music.playing = true; did = 'mac: next'; said = `Skipped to ${state.music.title}.`;
  } else if (/\b(prev|previous|back)\b/.test(lower)) {
    state.music.title = 'Midnight City — M83'; state.music.playing = true; did = 'mac: previous'; said = `Back to ${state.music.title}.`;
  } else if (/\bweather\b/.test(lower)) {
    did = 'weather'; said = 'It is 27 degrees and clear tonight.';
  } else if (/\bmusic\s*(?:vol|volume)\s*(\d{1,3})\b/.exec(lower)) {
    const v = Math.min(100, Number(/\bmusic\s*(?:vol|volume)\s*(\d{1,3})\b/.exec(lower)[1]));
    state.music.volume = v; did = `mac: volume ${v}`; said = `Mac music volume is ${v} percent.`;
  } else if (/\btheatre\s*source\s*(\w+)\b/.exec(lower)) {
    const s = /\btheatre\s*source\s*(\w+)\b/.exec(lower)[1].toUpperCase();
    state.theatre.source = s; did = `theatre: source ${s}`; said = `Home theatre switched to ${s}.`;
  } else if (/\bwhere\s+is\s+my\s+phone\b|\bfind\s+my\s+phone\b|\bring\s+my\s+phone\b/.test(lower)) {
    state.ringPhoneAt = Math.floor(Date.now() / 1000);
    did = 'phone: ring'; said = 'Ringing your phone now, boss.';
  }

  state.lastSaid = said;
  state.talks.push({ at: Math.floor(Date.now() / 1000), heard: text, did, said });
  prunedTalks();
  return said;
}

function handleDo(body) {
  const line = body.trim();
  const sp = line.indexOf(' ');
  const cmd = sp < 0 ? line : line.slice(0, sp);
  const arg = sp < 0 ? '' : line.slice(sp + 1);
  state.executed.push({ at: Date.now(), line });
  if (state.executed.length > 200) state.executed.shift();

  switch (cmd) {
    case 'say':
    case 'tell':
      return { ok: true, reply: handleSay(arg) };
    case 'model': {
      const m = arg.trim();
      state.answers.choice = m || 'auto';
      state.answers.now = m === 'auto' ? 'gemini-3.8-live' : m;
      state.model = state.answers.now.includes('4') ? '4-LIVE' : state.answers.now.includes('3.1') ? '3.1-LIVE' : '3.8-LIVE';
      return { ok: true, reply: `I answer with ${state.answers.now} now.` };
    }
    case 'mac': {
      const m = arg.trim().toLowerCase();
      if (m.startsWith('use ')) {
        const who = m.slice(4).trim();
        state.mac.worker = who === 'claude' ? 'claude' : 'gemini';
        return { ok: true, reply: `Mac helper switched to ${state.mac.worker}.` };
      }
      if (m.includes('pause')) { state.music.playing = false; return { ok: true, reply: 'Music paused.' }; }
      if (m.includes('play')) { state.music.playing = true; return { ok: true, reply: `Playing ${state.music.title}.` }; }
      if (m.includes('next')) { state.music.title = 'Resonance | HOME'; state.music.playing = true; return { ok: true, reply: `Skipped to ${state.music.title}.` }; }
      if (m.includes('previous') || m.includes('prev')) { state.music.title = 'Midnight City | M83'; state.music.playing = true; return { ok: true, reply: `Back to ${state.music.title}.` }; }
      const vm = /volume\s+(\d{1,3})/.exec(m);
      if (vm) { state.music.volume = Math.max(0, Math.min(100, Number(vm[1]))); return { ok: true, reply: `Music volume ${state.music.volume}%.` }; }
      return { ok: true, reply: `Mac: ${arg}` };
    }
    case 'talk':
      state.mood = arg === '1' ? 'listen' : 'idle';
      return { ok: true, reply: arg === '1' ? 'Talk mode on.' : 'Talk mode off.' };
    case 'line':
      state.line = true;
      return { ok: true, reply: 'New line opened.' };
    case 'restart':
      return { ok: true, reply: 'Restart requested (fake).' };
    case 'volume':
      state.volume = Math.max(10, Math.min(100, Number(arg) || 10));
      return { ok: true };
    case 'mute':
      state.muted = !state.muted;
      state.mood = state.muted ? 'muted' : 'idle';
      return { ok: true };
    case 'press':
      state.muted = false;
      state.mood = 'listen';
      setTimeout(() => { if (state.mood === 'listen') state.mood = 'idle'; }, 1500);
      return { ok: true };
    case 'silent':
      state.silent = arg === '1';
      return { ok: true };
    case 'mood':
      state.mood = arg || 'idle';
      return { ok: true };
    case 'send': {
      const [dev, btn] = arg.split('|');
      if (dev === 'THEATRE') {
        if (btn === 'power') state.theatre.on = !state.theatre.on;
        else if (btn === 'mute') state.theatre.muted = !state.theatre.muted;
        else if (btn === 'volume up') state.theatre.volume = Math.min(state.theatre.steps, state.theatre.volume + 1);
        else if (btn === 'volume down') state.theatre.volume = Math.max(0, state.theatre.volume - 1);
        else if (btn === 'input') {
          const srcs = ['TV', 'BT', 'HDMI', 'AUX'];
          state.theatre.source = srcs[(srcs.indexOf(state.theatre.source) + 1) % srcs.length];
        } else if (btn === 'music') state.theatre.source = 'MUSIC';
        else if (btn === 'movie') state.theatre.source = 'MOVIE';
        else if (btn === 'news') state.theatre.source = 'NEWS';
        else if (btn === 'play / pause') state.music.playing = !state.music.playing;
        else if (btn === 'next') state.music.title = 'Resonance — HOME';
        else if (btn === 'previous') state.music.title = 'Midnight City — M83';
      }
      return { ok: true };
    }
    case 'ac': {
      try {
        const j = JSON.parse(arg);
        if (typeof j.on === 'boolean') state.ac.on = j.on;
        if (typeof j.temp === 'number') state.ac.temp = Math.max(16, Math.min(30, j.temp));
        if (typeof j.mode === 'string') state.ac.mode = j.mode;
        if (typeof j.fan === 'string') state.ac.fan = j.fan;
        return { ok: true };
      } catch {
        return { ok: false, error: 'bad ac json' };
      }
    }
    case 'timer': {
      const [sub, v1, v2, v3, v4] = arg.split('|');
      if (sub === 'add') {
        const secs = Math.max(1, Number(v1) || 60);
        const id = Math.floor(Date.now() % 100000);
        const dev = (v3 || '').trim();
        const goal = (v4 || '').trim();
        const lbl = (v2 && v2.trim()) || (dev ? `${dev}${goal ? ' ' + goal : ''}` : 'Alarm');
        state.timers.push({
          id,
          name: lbl,
          label: lbl,
          kind: dev ? 'device' : 'alarm',
          device: dev,
          goal,
          words: dev ? `${dev} ${goal}`.trim() : 'Alarm',
          why: 'user',
          ringing: false,
          endsAt: Date.now() + secs * 1000,
        });
        return { ok: true, id };
      } else if (sub === 'edit') {
        const t = state.timers.find((x) => String(x.id) === v1);
        if (!t) return { ok: false, error: 'timer not found' };
        try {
          const patch = JSON.parse(arg.slice(sub.length + 1 + v1.length + 1));
          if (typeof patch.delta_seconds === 'number') t.endsAt = Math.max(Date.now() + 1000, t.endsAt + patch.delta_seconds * 1000);
          if (typeof patch.seconds === 'number') t.endsAt = Date.now() + Math.max(1, patch.seconds) * 1000;
          if (typeof patch.at === 'number') t.endsAt = patch.at * 1000;
          if (typeof patch.new_label === 'string' && patch.new_label.trim()) {
            t.label = patch.new_label.trim();
            t.name = patch.new_label.trim();
          }
          if (typeof patch.device === 'string') t.device = patch.device;
          if (typeof patch.goal === 'string') t.goal = patch.goal;
          return { ok: true };
        } catch {
          return { ok: false, error: 'bad edit json' };
        }
      } else if (sub === 'cancel') {
        if (v1 === 'all') state.timers = [];
        else state.timers = state.timers.filter((t) => String(t.id) !== v1);
        return { ok: true };
      }
      return { ok: false };
    }
    case 'config': {
      if (arg.trim() === 'normal') {
        state.config = { ...state.config, version: 0, normal: true, trial: false, ear1: 0.75, ear2: 0.93, last_error: '' };
        return { ok: true, reply: 'Sensitivity reset to normal.' };
      }
      return { ok: false, error: 'bad config arg' };
    }
    case 'update': {
      const u = arg.trim();
      if (!state.update) return { ok: false, error: 'no update support' };
      if (u === 'check') return { ok: true, reply: 'Update check complete.' };
      if (u === 'status') return { ok: true, reply: `state=${state.update.state} ${state.update.progress}%` };
      state.update.state = 'downloading';
      state.update.progress = 25;
      return { ok: true, reply: `Installing v${u}` };
    }
    default:
      return { ok: false, error: '?' };
  }
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, `http://${req.headers.host}`);

  if (state.delayMs > 0 && !url.pathname.startsWith('/fake/')) {
    await new Promise((r) => setTimeout(r, state.delayMs));
  }
  if (state.dropNext && !url.pathname.startsWith('/fake/')) {
    state.dropNext = false;
    req.socket.destroy();
    return;
  }
  if (state.failNext > 0 && !url.pathname.startsWith('/fake/')) {
    state.failNext--;
    res.writeHead(503, { 'Content-Type': 'text/plain' });
    res.end('simulated failure');
    return;
  }

  if (req.method === 'GET' && url.pathname === '/state') {
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify(buildState()));
    return;
  }
  if (req.method === 'GET' && url.pathname === '/screen') {
    res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
    res.end(buildScreen());
    return;
  }
  if (req.method === 'GET' && url.pathname === '/face') {
    const idxParam = url.searchParams.get('idx');
    if (idxParam !== null) faceIndex = Number(idxParam) || 0;
    const fb = currentFaceBytes();
    if (!fb) {
      res.writeHead(404);
      res.end('no face snapshot');
      return;
    }
    res.writeHead(200, { 'Content-Type': 'application/octet-stream' });
    res.end(fb);
    return;
  }
  if (req.method === 'GET' && url.pathname === '/codes') {
    res.writeHead(200, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end(CODES.join('\n') + '\n');
    return;
  }

  let body = '';
  for await (const chunk of req) body += chunk;

  if (req.method === 'POST' && url.pathname === '/do') {
    const r = handleDo(body);
    res.writeHead(r.ok ? 200 : 400, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end(r.reply ? r.reply : r.ok ? 'ok' : r.error || '?');
    return;
  }

  if (req.method === 'POST' && url.pathname === '/config') {
    try {
      const j = JSON.parse(body || '{}');
      state.executed.push({ at: Date.now(), line: `config v${j.version} ${JSON.stringify(j.values)}` });
      state.config = {
        ...state.config,
        version: Number(j.version) || state.config.version + 1,
        normal: false,
        trial: true,
        ear1: j.values?.ear1_limit ?? state.config.ear1,
        ear2: j.values?.ear2_limit ?? state.config.ear2,
        last_error: '',
      };
      res.writeHead(200, { 'Content-Type': 'application/json' });
      res.end('{"ok":true}');
    } catch {
      res.writeHead(400, { 'Content-Type': 'application/json' });
      res.end('{"ok":false}');
    }
    return;
  }

  if (req.method === 'POST' && url.pathname === '/vision') {
    let kb = 0;
    try {
      const j = JSON.parse(body || '{}');
      kb = Math.round(((j.image_jpeg_b64 || '').length * 0.75) / 1024);
    } catch {}
    state.executed.push({ at: Date.now(), line: `vision (${kb} KB, not kept)` });
    res.writeHead(200, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end(`Simulated view (${kb} KB, not saved): that looks like a desk setup, boss.`);
    return;
  }

  // Test/fault control endpoints (fake only)
  if (url.pathname === '/fake/ring' && req.method === 'POST') {
    state.ringPhoneAt = Math.floor(Date.now() / 1000);
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: true, ring_phone_at: state.ringPhoneAt }));
    return;
  }
  if (url.pathname === '/fake/state' && req.method === 'POST') {
    Object.assign(state, JSON.parse(body || '{}'));
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: true, mood: state.mood, delayMs: state.delayMs, failNext: state.failNext, extended: state.extended }));
    return;
  }
  if (url.pathname === '/fake/executed' && req.method === 'GET') {
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify(state.executed));
    return;
  }
  if (url.pathname === '/fake/reset' && req.method === 'POST') {
    state.delayMs = 0; state.failNext = 0; state.dropNext = false; state.executed = [];
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end('{"ok":true}');
    return;
  }

  res.writeHead(404);
  res.end('not found');
});

server.listen(PORT, HOST, () => {
  console.log(`Fake Rowlet listening on http://${HOST}:${PORT} (extended=${EXTENDED})`);
});
