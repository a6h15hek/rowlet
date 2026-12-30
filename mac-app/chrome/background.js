// Rowlet Music MV3 background service worker.
// Talks only to Rowlet's native messaging host (local.rowlet.music) — no open ports, no webpage access.
const HOST = 'local.rowlet.music';
const YT_URLS = ['https://www.youtube.com/*', 'https://music.youtube.com/*'];

let port = null;
let reconnectMs = 500;
let reconnectTimer = null;
let musicTabId = null;
let lastPlayedTabId = null;
const lexaTabIds = new Set();
const tabStates = new Map();
const lastPlayedAt = new Map();

function sleep(ms) { return new Promise((r) => setTimeout(r, ms)); }

function isAllowedUrl(raw) {
  try {
    const u = new URL(String(raw || ''));
    return u.protocol === 'https:' && !u.username && !u.password && !u.port && (u.hostname === 'www.youtube.com' || u.hostname === 'music.youtube.com');
  } catch {
    return false;
  }
}

function videoId(u) {
  try {
    const x = new URL(String(u || '').trim());
    if (x.protocol !== 'https:' || x.username || x.password || x.port) return '';
    const h = x.hostname.toLowerCase();
    if (h === 'youtu.be') { const m = /^\/([\w-]{6,})(?:\/|$)/.exec(x.pathname); return m ? m[1] : ''; }
    if (!['youtube.com', 'www.youtube.com', 'm.youtube.com', 'music.youtube.com'].includes(h)) return '';
    if (x.pathname === '/watch') { const v = x.searchParams.get('v') || ''; return /^[\w-]{6,}$/.test(v) ? v : ''; }
    const m = /^\/(?:live|shorts)\/([\w-]{6,})(?:\/|$)/.exec(x.pathname);
    return m ? m[1] : '';
  } catch {
    return '';
  }
}

function isWatchUrl(u) {
  return !!videoId(u) || /^https:\/\/music\.youtube\.com\/watch\b/i.test(String(u || ''));
}

function cleanTitle(s) {
  return String(s || '').replace(/^\(\d+\)\s*/, '').replace(/\s*-\s*YouTube(?:\s+Music)?.*$/i, '').replace(/\s+/g, ' ').trim();
}

function sendNative(msg) {
  if (!port) return;
  try { port.postMessage(msg); } catch {}
}

async function queryYouTubeTabs() {
  try {
    const tabs = await chrome.tabs.query({ url: YT_URLS });
    return tabs.filter((t) => !t.incognito && t.id !== undefined);
  } catch {
    return [];
  }
}

function compactTab(t) {
  const st = tabStates.get(t.id);
  return {
    id: t.id,
    windowId: t.windowId,
    index: t.index,
    active: !!t.active,
    audible: !!t.audible,
    url: t.url || '',
    title: cleanTitle(st?.title || t.title || ''),
    paused: st ? !!st.paused : !t.audible,
    second: st?.second || 0,
    length: st?.length || 0,
    isLexa: lexaTabIds.has(t.id),
  };
}

async function pickMusicTab() {
  const tabs = await queryYouTubeTabs();
  if (!tabs.length) {
    musicTabId = null;
    return null;
  }
  const byId = new Map(tabs.map((t) => [t.id, t]));
  // 1. Any currently playing watch tab wins (even if the owner opened it).
  const playing = tabs.find((t) => isWatchUrl(t.url) && (t.audible || tabStates.get(t.id)?.paused === false));
  if (playing) { musicTabId = playing.id; return playing; }
  // 2. Last tab that actually played video.
  const rankedPlayed = tabs.filter((t) => lastPlayedAt.has(t.id)).sort((a, b) => (lastPlayedAt.get(b.id) || 0) - (lastPlayedAt.get(a.id) || 0));
  if (rankedPlayed.length && isWatchUrl(rankedPlayed[0].url)) { musicTabId = rankedPlayed[0].id; return rankedPlayed[0]; }
  // 3. Previously selected music tab if it is still open on a watch page.
  if (musicTabId !== null && byId.has(musicTabId) && isWatchUrl(byId.get(musicTabId).url)) return byId.get(musicTabId);
  // 4. Active YouTube tab, else any watch tab, else previously selected tab, else last tab.
  const chosen = tabs.find((t) => t.active && isWatchUrl(t.url))
    || tabs.find((t) => isWatchUrl(t.url))
    || tabs.find((t) => t.active)
    || (musicTabId !== null && byId.get(musicTabId))
    || (lastPlayedTabId !== null && byId.get(lastPlayedTabId))
    || tabs[tabs.length - 1];
  musicTabId = chosen.id;
  return chosen;
}

async function sendToContent(tabId, msg) {
  for (let attempt = 0; attempt < 4; attempt++) {
    try {
      return await chrome.tabs.sendMessage(tabId, msg);
    } catch (e) {
      const m = String(e?.message || '');
      if (attempt < 3 && /Receiving end does not exist|message port closed|message channel closed/i.test(m)) {
        try { await chrome.scripting.executeScript({ target: { tabId }, files: ['content.js'] }); } catch {}
        await sleep(attempt === 0 ? 180 : 350);
        continue;
      }
      return { ok: false, why: m || 'content script unavailable' };
    }
  }
  return { ok: false, why: 'content script unavailable' };
}

async function waitForTabUrl(tabId, matchFn, timeoutMs = 4500) {
  const start = Date.now();
  while (Date.now() - start < timeoutMs) {
    try {
      const t = await chrome.tabs.get(tabId);
      if (matchFn(t.url || '') && (t.status === 'complete' || Date.now() - start > 900)) return t;
    } catch {
      return null;
    }
    await sleep(80);
  }
  try { return await chrome.tabs.get(tabId); } catch { return null; }
}

async function getMusicState(targetTab) {
  const t = targetTab || await pickMusicTab();
  if (!t) return null;
  const r = await sendToContent(t.id, { cmd: 'state' });
  const base = {
    tabId: t.id,
    windowId: t.windowId,
    index: t.index + 1,
    active: !!t.active,
    url: t.url || '',
    title: cleanTitle(t.title || ''),
    paused: !t.audible,
    second: 0,
    length: 0,
    ad: false,
    ended: false,
    hasVideo: false,
  };
  if (r?.ok && r.state) {
    const merged = { ...base, ...r.state, tabId: t.id, windowId: t.windowId, index: t.index + 1, active: !!t.active };
    merged.title = cleanTitle(merged.title || base.title);
    tabStates.set(t.id, { ...merged, updatedAt: Date.now() });
    if (!merged.paused && merged.hasVideo) {
      lastPlayedTabId = t.id;
      lastPlayedAt.set(t.id, Date.now());
    }
    return merged;
  }
  return tabStates.get(t.id) ? { ...base, ...tabStates.get(t.id) } : base;
}

async function ensureSingleTab(url, { focus = false } = {}) {
  const existing = await pickMusicTab();
  if (existing) {
    await chrome.tabs.update(existing.id, { url, ...(focus ? { active: true } : {}) });
    musicTabId = existing.id;
    return { tabId: existing.id, windowId: existing.windowId, created: false };
  }
  let created;
  try {
    const wins = await chrome.windows.getAll({ windowTypes: ['normal'] });
    const normal = wins.find((w) => !w.incognito && w.focused) || wins.find((w) => !w.incognito);
    if (normal) {
      created = await chrome.tabs.create({ windowId: normal.id, url, active: true });
    } else {
      const w = await chrome.windows.create({ url, focused: true, incognito: false });
      created = w.tabs?.[0];
    }
  } catch {
    const w = await chrome.windows.create({ url, focused: true, incognito: false });
    created = w.tabs?.[0];
  }
  if (!created) throw new Error('could not open YouTube tab');
  musicTabId = created.id;
  lexaTabIds.add(created.id);
  return { tabId: created.id, windowId: created.windowId, created: true };
}

async function pushHello() {
  const tabs = await queryYouTubeTabs();
  const music = await getMusicState();
  sendNative({ event: 'hello', version: '1.0.0', tabs: tabs.map(compactTab), music });
}

async function handleCommand(msg) {
  const { id, cmd } = msg;
  const reply = (ok, payload) => sendNative(ok ? { id, ok: true, data: payload } : { id, ok: false, why: String(payload || 'failed') });
  try {
    if (cmd === 'ping') return reply(true, { pong: true });
    if (cmd === 'hello') { await pushHello(); return; }

    if (cmd === 'tabs') {
      const tabs = await queryYouTubeTabs();
      return reply(true, { tabs: tabs.map(compactTab) });
    }

    if (cmd === 'state') {
      const music = await getMusicState();
      const tabs = await queryYouTubeTabs();
      return reply(true, { music, tabs: tabs.map(compactTab), tabCount: tabs.length });
    }

    if (cmd === 'play' || cmd === 'pause' || cmd === 'toggle' || cmd === 'seek' || cmd === 'next' || cmd === 'skip_ad') {
      const t = await pickMusicTab();
      if (!t) return reply(false, 'no music tab is open');
      const r = await sendToContent(t.id, { cmd, mode: msg.mode, seconds: msg.seconds, waitMs: cmd === 'play' ? 1200 : undefined });
      if (!r?.ok) return reply(false, r?.why || `could not ${cmd}`);
      const music = r.state ? { ...r.state, tabId: t.id, windowId: t.windowId, index: t.index + 1, active: !!t.active, title: cleanTitle(r.state.title || t.title || '') } : await getMusicState(await chrome.tabs.get(t.id).catch(() => t));
      if (music) tabStates.set(t.id, { ...music, updatedAt: Date.now() });
      if (cmd === 'play' && music) {
        lastPlayedTabId = t.id;
        lastPlayedAt.set(t.id, Date.now());
      }
      sendNative({ event: 'state', music });
      return reply(true, { music, moved: r.moved, skipped: r.skipped });
    }

    if (cmd === 'navigate') {
      if (!isAllowedUrl(msg.url)) return reply(false, 'only YouTube addresses are allowed');
      const targetVid = videoId(msg.url);
      const { tabId, windowId, created } = await ensureSingleTab(msg.url, { focus: !!msg.focus });
      await waitForTabUrl(tabId, (u) => (targetVid ? videoId(u) === targetVid : u.startsWith(msg.url.split('#')[0])), 4500);
      let music = null;
      if (msg.autoplay !== false) {
        // Wait briefly for the video element to bind, seek if asked, and play.
        const r = await sendToContent(tabId, {
          cmd: 'play',
          seek: Number.isFinite(Number(msg.seek)) && Number(msg.seek) > 0 ? Number(msg.seek) : 0,
          expectVideoId: targetVid,
          waitMs: 3200,
        });
        if (r?.state) {
          music = { ...r.state, tabId, windowId, title: cleanTitle(r.state.title || '') };
          tabStates.set(tabId, { ...music, updatedAt: Date.now() });
        }
      }
      if (!music) music = await getMusicState(await chrome.tabs.get(tabId).catch(() => null));
      if (music && !music.paused) {
        lastPlayedTabId = tabId;
        lastPlayedAt.set(tabId, Date.now());
      }
      sendNative({ event: 'state', music });
      return reply(true, { tabId, windowId, created, music });
    }

    if (cmd === 'search') {
      const q = String(msg.query || '').trim();
      if (!q) return reply(false, 'empty search query');
      const url = `https://www.youtube.com/results?search_query=${encodeURIComponent(q).replace(/%20/g, '+')}`;
      const { tabId, windowId, created } = await ensureSingleTab(url, { focus: !!msg.focus });
      await waitForTabUrl(tabId, (u) => u.includes('/results') && u.includes('search_query='), 3500);
      const r = await sendToContent(tabId, { cmd: 'results', query: q, waitMs: 5500 });
      if (!r?.ok) return reply(false, r?.why || 'could not read YouTube search results');
      return reply(true, { tabId, windowId, created, candidates: r.candidates || [] });
    }

    if (cmd === 'focus') {
      const t = await pickMusicTab();
      if (!t) return reply(false, 'no music tab is open');
      await chrome.tabs.update(t.id, { active: true });
      await chrome.windows.update(t.windowId, { focused: true });
      return reply(true, { tabId: t.id, windowId: t.windowId, title: cleanTitle(tabStates.get(t.id)?.title || t.title || '') });
    }

    if (cmd === 'close') {
      const t = await pickMusicTab();
      if (!t) return reply(false, 'no music tab is open');
      const music = await getMusicState(t);
      tabStates.delete(t.id);
      lastPlayedAt.delete(t.id);
      lexaTabIds.delete(t.id);
      if (musicTabId === t.id) musicTabId = null;
      if (lastPlayedTabId === t.id) lastPlayedTabId = null;
      await chrome.tabs.remove(t.id);
      sendNative({ event: 'tab_closed', closedTab: music || compactTab(t) });
      return reply(true, { closedTab: music || compactTab(t) });
    }

    if (cmd === 'tidy') {
      const tabs = await queryYouTubeTabs();
      const keep = await pickMusicTab();
      let closed = 0;
      if (keep) {
        const keepVid = videoId(keep.url);
        for (const t of tabs) {
          if (t.id === keep.id) continue;
          const dup = keepVid && videoId(t.url) === keepVid;
          if (lexaTabIds.has(t.id) || (dup && lexaTabIds.has(keep.id))) {
            await chrome.tabs.remove(t.id).catch(() => {});
            lexaTabIds.delete(t.id);
            tabStates.delete(t.id);
            closed++;
          }
        }
      }
      return reply(true, { closed, keepTabId: keep?.id || null });
    }

    return reply(false, `unknown command: ${cmd}`);
  } catch (e) {
    return reply(false, String(e?.message || e));
  }
}

function connectNative() {
  if (port) return;
  try {
    port = chrome.runtime.connectNative(HOST);
  } catch {
    scheduleReconnect();
    return;
  }
  const myPort = port;
  const okTimer = setTimeout(() => { if (port === myPort) reconnectMs = 500; }, 2000);
  port.onMessage.addListener((msg) => {
    reconnectMs = 500;
    if (!msg || !msg.cmd) return;
    if (msg.cmd === 'hello') { pushHello().catch(() => {}); return; }
    if (msg.id !== undefined) handleCommand(msg);
  });
  port.onDisconnect.addListener(() => {
    clearTimeout(okTimer);
    if (port === myPort) port = null;
    scheduleReconnect();
  });
  pushHello().catch(() => {});
}

function scheduleReconnect() {
  if (reconnectTimer) return;
  reconnectTimer = setTimeout(() => {
    reconnectTimer = null;
    connectNative();
  }, reconnectMs);
  reconnectMs = Math.min(5000, reconnectMs * 2);
}

chrome.runtime.onMessage.addListener((msg, sender) => {
  if (sender.id !== chrome.runtime.id || !sender.tab || sender.tab.incognito) return;
  if (msg?.event === 'state' && msg.state) {
    const tabId = sender.tab.id;
    const st = { ...msg.state, tabId, windowId: sender.tab.windowId, index: sender.tab.index + 1, active: !!sender.tab.active, title: cleanTitle(msg.state.title || sender.tab.title || ''), updatedAt: Date.now() };
    tabStates.set(tabId, st);
    if (!st.paused && st.hasVideo) {
      musicTabId = tabId;
      lastPlayedTabId = tabId;
      lastPlayedAt.set(tabId, Date.now());
    } else if (musicTabId === null && isWatchUrl(st.url)) {
      musicTabId = tabId;
    }
    if (port && (musicTabId === tabId || !st.paused)) sendNative({ event: 'state', music: st });
  }
});

chrome.tabs.onRemoved.addListener((tabId) => {
  const prev = tabStates.get(tabId);
  const wasMusic = tabId === musicTabId || tabId === lastPlayedTabId;
  tabStates.delete(tabId);
  lastPlayedAt.delete(tabId);
  lexaTabIds.delete(tabId);
  if (tabId === musicTabId) musicTabId = null;
  if (tabId === lastPlayedTabId) lastPlayedTabId = null;
  if (wasMusic && prev) sendNative({ event: 'tab_closed', closedTab: prev });
});

chrome.tabs.onUpdated.addListener((tabId, changeInfo, tab) => {
  if (tab.incognito) return;
  if (changeInfo.url && !isAllowedUrl(changeInfo.url)) {
    const prev = tabStates.get(tabId);
    const wasMusic = tabId === musicTabId || tabId === lastPlayedTabId;
    tabStates.delete(tabId);
    lastPlayedAt.delete(tabId);
    if (tabId === musicTabId) musicTabId = null;
    if (tabId === lastPlayedTabId) lastPlayedTabId = null;
    if (wasMusic && prev) sendNative({ event: 'tab_closed', closedTab: prev });
  }
});

setInterval(() => {
  if (port) sendNative({ event: 'ping' });
  else connectNative();
}, 20000);

connectNative();
