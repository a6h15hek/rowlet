// Fake Chrome extension client speaking the same JSON-lines protocol over music.sock as helper/native-host.mjs.
// Simulates real single-tab YouTube playback, paused time progression, search results, ad skip, and mid-session drop.
import { createConnection } from 'node:net';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

export function startFakeExtension(dataDir, { initialMusic = null, searchResults = null, onCmd = null } = {}) {
  const sockPath = join(dataDir, 'music.sock');
  const tabsPath = join(dataDir, 'tabs.txt');
  const readTabs = () => {
    try {
      const lines = readFileSync(tabsPath, 'utf8').trim().split('\n');
      if (lines[0] !== 'open') return [];
      return lines.slice(1).filter(Boolean).map((l) => {
        const [w, i, active, loading, url, ...t] = l.split('¦');
        return { w, i: +i, active: active === 'true', loading: loading === 'true', url, title: t.join('¦') };
      });
    } catch { return []; }
  };
  const writeTabs = (list) => {
    const out = ['open', ...list.map((t, idx) => `${t.w || '1'}¦${idx + 1}¦${t.active ? 'true' : 'false'}¦${t.loading ? 'true' : 'false'}¦${t.url}¦${t.title}`)];
    writeFileSync(tabsPath, out.join('\n') + '\n');
  };
  const vidOf = (u) => /(?:watch\?(?:.*&)?v=|shorts\/)([\w-]{6,})/.exec(String(u || ''))?.[1] || '';
  const isYt = (u) => /^https:\/\/(?:www|music)\.youtube\.com\//.test(String(u || ''));

  let sock = null;
  let closed = false;
  let music = initialMusic ? { ...initialMusic } : null;
  let lexaIds = new Set();
  const cmdLog = [];

  const defaultResults = (q) => [
    { v: 'badShort1', title: `${q} #shorts`, url: `https://www.youtube.com/shorts/badShort1`, channel: 'Fan', seconds: 30, isShort: true },
    { v: 'badReact1', title: `Reaction to ${q}`, url: `https://www.youtube.com/watch?v=badReact1`, channel: 'Reacts', seconds: 420 },
    { v: 'badCover1', title: `${q} Cover by Random`, url: `https://www.youtube.com/watch?v=badCover1`, channel: 'Covers', seconds: 220 },
    { v: 'badLive01', title: `${q} 24/7 Live Radio`, url: `https://www.youtube.com/watch?v=badLive01`, channel: 'Radio', seconds: 0, isLive: true },
    {
      v: /jubin/i.test(q) ? 'fD6SzYIRr4c' : /arijit/i.test(q) ? 'kXHiIxx2atA' : /kesariya/i.test(q) ? 'BddP6PYo2gs' : /zingat|zingaat/i.test(q) ? 'zng0001' : /next/i.test(q) ? 'nxt0001' : 'vid' + q.replace(/[^a-z0-9]/gi, '').slice(0, 8),
      title: /jukebox|songs|hits|mix/i.test(q) ? `Best of ${q} | Audio Jukebox` : `${q} | Official Video`,
      url: `https://www.youtube.com/watch?v=${/jubin/i.test(q) ? 'fD6SzYIRr4c' : /arijit/i.test(q) ? 'kXHiIxx2atA' : /kesariya/i.test(q) ? 'BddP6PYo2gs' : /zingat|zingaat/i.test(q) ? 'zng0001' : /next/i.test(q) ? 'nxt0001' : 'vid' + q.replace(/[^a-z0-9]/gi, '').slice(0, 8)}`,
      channel: 'T-Series',
      seconds: /jukebox|songs|hits|mix/i.test(q) ? 3200 : 255,
      isVerified: true,
    },
  ];

  const syncTabs = (url, title, opts = {}) => {
    let list = readTabs();
    const yt = list.find((t) => isYt(t.url) && (opts.preferredTabId ? `${t.w}:${t.i}` === opts.preferredTabId : true)) || list.find((t) => isYt(t.url));
    if (yt) {
      yt.url = url;
      yt.title = `${title} - YouTube`;
      writeTabs(list);
      return { w: yt.w, i: yt.i, created: false };
    }
    list.push({ w: '1', i: list.length + 1, active: true, loading: false, url, title: `${title} - YouTube` });
    writeTabs(list);
    lexaIds.add(`1:${list.length}`);
    return { w: '1', i: list.length, created: true };
  };

  const handle = (msg) => {
    cmdLog.push(msg);
    if (onCmd) { const custom = onCmd(msg, music); if (custom === 'DROP') { sock?.destroy(); return; } if (custom) { sock?.write(JSON.stringify({ id: msg.id, ...custom }) + '\n'); return; } }
    const reply = (ok, dataOrWhy) => {
      if (!sock || sock.destroyed) return;
      sock.write(JSON.stringify(ok ? { id: msg.id, ok: true, data: dataOrWhy } : { id: msg.id, ok: false, why: dataOrWhy }) + '\n');
    };
    const { cmd } = msg;
    if (cmd === 'ping') return reply(true, { pong: true });
    if (cmd === 'state') {
      const yt = readTabs().find((t) => isYt(t.url));
      if (!yt && !music?.hasVideo) music = null;
      return reply(true, { music: yt ? music : null });
    }
    if (cmd === 'pause') {
      if (!music) return reply(false, 'no music tab is open');
      music = { ...music, paused: true };
      return reply(true, { music });
    }
    if (cmd === 'play') {
      if (!music) return reply(false, 'no music tab is open');
      music = { ...music, paused: false };
      return reply(true, { music });
    }
    if (cmd === 'seek') {
      if (!music) return reply(false, 'no music tab is open');
      const dur = music.length || 300;
      const sec = msg.mode === 'middle' ? Math.floor(dur / 2) : msg.mode === 'start' ? 0 : msg.mode === 'abs' ? msg.seconds : Math.max(0, (music.second || 0) + msg.seconds);
      music = { ...music, second: Math.min(dur - 1, Math.max(0, sec)) };
      return reply(true, { music });
    }
    if (cmd === 'next') {
      if (!music) return reply(false, 'no music tab is open');
      const nextUrl = 'https://www.youtube.com/watch?v=nextAuto01';
      const title = 'Auto Next Song';
      const t = syncTabs(nextUrl, title);
      music = { tabId: 2, windowId: Number(t.w), index: t.i, active: true, url: nextUrl, v: 'nextAuto01', title, hasVideo: true, paused: false, second: 0, length: 240 };
      return reply(true, { moved: true, music });
    }
    if (cmd === 'search') {
      const q = msg.query || '';
      syncTabs(`https://www.youtube.com/results?search_query=${encodeURIComponent(q)}`, q);
      const candidates = typeof searchResults === 'function' ? searchResults(q) : (searchResults || defaultResults(q));
      return reply(true, { tabId: 2, windowId: 1, created: false, candidates });
    }
    if (cmd === 'navigate') {
      const v = vidOf(msg.url);
      const title = music && music.v === v ? music.title
        : v === 'BddP6PYo2gs' ? 'Kesariya - Brahmāstra'
        : v === 'fD6SzYIRr4c' ? 'Romantic Hits By Jubin Nautiyal'
        : v === 'kXHiIxx2atA' ? 'Best of Arijit Singh'
        : v === 'zng0001' ? 'Zingaat - Sairat'
        : `Song ${v}`;
      const t = syncTabs(msg.url, title);
      music = {
        tabId: 2,
        windowId: Number(t.w),
        index: t.i,
        active: true,
        url: msg.url,
        v,
        title,
        hasVideo: true,
        paused: msg.autoplay === false,
        second: Number(msg.seek) || 0,
        length: 268,
      };
      return reply(true, { tabId: 2, windowId: Number(t.w), created: t.created, music });
    }
    if (cmd === 'focus') {
      const list = readTabs();
      const yt = list.find((t) => isYt(t.url));
      if (!yt) return reply(false, 'no music tab is open');
      for (const t of list) if (t.w === yt.w) t.active = (t === yt);
      writeTabs(list);
      return reply(true, { tabId: 2, windowId: Number(yt.w), title: music?.title || yt.title });
    }
    if (cmd === 'close') {
      const list = readTabs();
      const idx = list.findIndex((t) => isYt(t.url));
      if (idx < 0) return reply(false, 'no music tab is open');
      const closedTab = music || { url: list[idx].url, title: list[idx].title, second: 0, length: 0 };
      list.splice(idx, 1);
      writeTabs(list);
      music = null;
      sock?.write(JSON.stringify({ event: 'tab_closed', closedTab }) + '\n');
      return reply(true, { closedTab });
    }
    reply(false, `unknown cmd ${cmd}`);
  };

  return new Promise((resolve, reject) => {
    const attempt = (tries = 0) => {
      if (closed) return reject(new Error('closed'));
      const c = createConnection(sockPath);
      c.on('error', () => {
        c.destroy();
        if (tries < 40) setTimeout(() => attempt(tries + 1), 100);
        else reject(new Error('could not connect to music.sock'));
      });
      c.on('connect', () => {
        sock = c;
        let buf = '';
        c.on('data', (d) => {
          buf += d.toString('utf8');
          for (;;) {
            const i = buf.indexOf('\n'); if (i < 0) break;
            const l = buf.slice(0, i).trim(); buf = buf.slice(i + 1);
            if (l) { try { handle(JSON.parse(l)); } catch {} }
          }
        });
        c.write(JSON.stringify({ event: 'hello', version: '1.0.0', tabs: [], music }) + '\n');
        resolve({
          cmdLog,
          getMusic: () => music,
          setMusic: (m) => { music = m; c.write(JSON.stringify({ event: 'state', music }) + '\n'); },
          close: () => { closed = true; c.destroy(); },
        });
      });
    };
    attempt();
  });
}
