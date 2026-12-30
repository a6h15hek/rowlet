// Rowlet Music content script (www.youtube.com and music.youtube.com only).
// Only answers messages from its own background service worker; ignores webpage messages.
(() => {
  if (globalThis.__rowletMusicLoaded) return;
  globalThis.__rowletMusicLoaded = true;

  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const isMusicSite = location.hostname === 'music.youtube.com';

  function videoIdFromUrl(u) {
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

  function cleanTitle(s) {
    return String(s || '').replace(/^\(\d+\)\s*/, '').replace(/\s*-\s*YouTube(?:\s+Music)?.*$/i, '').replace(/\s+/g, ' ').trim();
  }

  function readTitle() {
    if (isMusicSite) {
      const m = document.querySelector('ytmusic-player-bar .title')?.textContent?.trim();
      if (m) return cleanTitle(m);
    }
    const h = document.querySelector('ytd-watch-metadata h1 yt-formatted-string, h1.ytd-watch-metadata')?.textContent?.trim();
    const doc = cleanTitle(document.title);
    if (doc && !/^YouTube(?:\s+Music)?$/i.test(doc)) return doc;
    const cleanedH = cleanTitle(h || '');
    return /^YouTube(?:\s+Music)?$/i.test(cleanedH) ? '' : cleanedH;
  }

  function getVideo() {
    return document.querySelector('video.html5-main-video') || document.querySelector('video');
  }

  function adShowing() {
    const p = document.querySelector('#movie_player');
    return !!(p && (p.classList.contains('ad-showing') || p.classList.contains('ad-interrupting')));
  }

  function trySkipAd() {
    const btn = document.querySelector('.ytp-skip-ad-button, .ytp-ad-skip-button-modern, .ytp-ad-skip-button, button.ytp-skip-ad-button__text');
    if (btn && btn.offsetParent !== null) { btn.click(); return true; }
    return false;
  }

  function isWatchPage() {
    return /\/watch\b/.test(location.pathname) || (isMusicSite && !!videoIdFromUrl(location.href));
  }

  function snapshot() {
    const watch = isWatchPage();
    const v = watch ? getVideo() : null;
    const ad = watch && adShowing();
    const title = watch ? readTitle() : '';
    const second = v && Number.isFinite(v.currentTime) ? Math.max(0, Math.floor(v.currentTime)) : 0;
    const length = v && Number.isFinite(v.duration) && v.duration > 0 ? Math.floor(v.duration) : 0;
    return {
      url: location.href,
      v: videoIdFromUrl(location.href),
      title,
      hasVideo: !!v,
      paused: v ? v.paused : true,
      ended: v ? v.ended : false,
      second,
      length,
      ad,
    };
  }

  function parseDur(text) {
    const m = /(?:(\d+):)?(\d{1,2}):(\d{2})/.exec(String(text || ''));
    if (!m) return 0;
    return (m[1] ? Number(m[1]) * 3600 : 0) + Number(m[2]) * 60 + Number(m[3]);
  }

  function scrapeResults() {
    const items = [];
    if (isMusicSite) {
      for (const row of document.querySelectorAll('ytmusic-responsive-list-item-renderer')) {
        const a = row.querySelector('a[href*="watch?v="]');
        if (!a) continue;
        const href = a.href.split('&list=')[0];
        const v = videoIdFromUrl(href);
        if (!v) continue;
        const title = (a.textContent || '').trim();
        const sub = (row.querySelector('.secondary-flex-columns')?.textContent || '').replace(/\s+/g, ' ').trim();
        items.push({
          title,
          url: `https://music.youtube.com/watch?v=${v}`,
          v,
          channel: sub,
          durationText: sub,
          seconds: parseDur(sub),
          isLive: /\blive\b/i.test(sub),
          isShort: false,
          isVerified: false,
        });
        if (items.length >= 12) break;
      }
      return items;
    }

    for (const card of document.querySelectorAll('ytd-video-renderer')) {
      const a = card.querySelector('a#video-title');
      if (!a || !a.href) continue;
      const href = a.href;
      if (href.includes('/shorts/')) continue;
      const v = videoIdFromUrl(href);
      if (!v) continue;
      const title = (a.getAttribute('title') || a.textContent || '').replace(/\s+/g, ' ').trim();
      if (!title) continue;
      const channelEl = card.querySelector('#channel-info ytd-channel-name a, #channel-name a');
      const channel = (channelEl?.textContent || '').replace(/\s+/g, ' ').trim();
      const durEl = card.querySelector('ytd-thumbnail-overlay-time-status-renderer #text, span.ytd-thumbnail-overlay-time-status-renderer, badge-shape .yt-badge-shape__text');
      const durationText = (durEl?.textContent || '').replace(/\s+/g, ' ').trim();
      const badges = (card.querySelector('.badge-style-type-live-now, .badge-style-type-live-now-alternate, ytd-thumbnail-overlay-time-status-renderer[overlay-style="LIVE"]') ? 'LIVE ' : '') +
        (card.innerText || '').slice(0, 240);
      const isLive = /^LIVE\b/i.test(badges) || /\blive\s+now\b/i.test(durationText);
      const isVerified = !!card.querySelector('ytd-channel-name ytd-badge-supported-renderer .badge-style-type-verified, ytd-channel-name ytd-badge-supported-renderer .badge-style-type-verified-artist');
      items.push({
        title,
        url: `https://www.youtube.com/watch?v=${v}`,
        v,
        channel,
        durationText,
        seconds: parseDur(durationText),
        isLive,
        isShort: false,
        isVerified,
      });
      if (items.length >= 12) break;
    }
    return items;
  }

  async function waitForResults(waitMs = 5500) {
    const end = Date.now() + waitMs;
    let firstAt = 0;
    while (Date.now() < end) {
      const items = scrapeResults();
      if (items.length >= 6) return items;
      if (items.length > 0) {
        if (!firstAt) firstAt = Date.now();
        if (Date.now() - firstAt > 350) return items;
      }
      await sleep(100);
    }
    return scrapeResults();
  }

  async function waitForVideo(expectVid, waitMs = 3000) {
    const end = Date.now() + waitMs;
    while (Date.now() < end) {
      const v = getVideo();
      const curVid = videoIdFromUrl(location.href);
      if (v && (!expectVid || curVid === expectVid) && v.readyState >= 1) return v;
      if (v && (!expectVid || curVid === expectVid) && Date.now() > end - 1200) return v;
      await sleep(100);
    }
    return getVideo();
  }

  async function doPlay(msg) {
    const skipped = trySkipAd();
    const v = await waitForVideo(msg.expectVideoId || '', msg.waitMs || 2500);
    if (!v) return { ok: false, why: 'no video on this page', state: snapshot() };
    const seekTo = Number(msg.seek) || 0;
    if (seekTo > 0 && (!adShowing())) {
      try {
        if (Number.isFinite(v.duration) && v.duration > 5) v.currentTime = Math.min(seekTo, Math.max(0, v.duration - 2));
        else v.currentTime = seekTo;
      } catch {}
    }
    if (v.paused) {
      // Do not block forever if Chrome buffers a muted/seeking stream: fire play() and wait at most 250 ms.
      await Promise.race([v.play().catch(() => {}), sleep(250)]);
    }
    if (v.paused) {
      await sleep(120);
      if (v.paused) await Promise.race([v.play().catch(() => {}), sleep(200)]);
    }
    return { ok: true, skipped, state: snapshot() };
  }

  async function doNext() {
    const beforeUrl = location.href;
    const beforeTitle = readTitle();
    const btn = document.querySelector(isMusicSite ? 'ytmusic-player-bar .next-button' : '.ytp-next-button');
    if (!btn) return { ok: true, moved: false, state: snapshot() };
    btn.click();
    const end = Date.now() + 2800;
    while (Date.now() < end) {
      await sleep(100);
      const nowUrl = location.href;
      const nowTitle = readTitle();
      const vidChanged = videoIdFromUrl(nowUrl) && videoIdFromUrl(nowUrl) !== videoIdFromUrl(beforeUrl);
      const titleChanged = nowTitle && nowTitle !== beforeTitle;
      if (titleChanged || (vidChanged && Date.now() > end - 1400)) {
        return { ok: true, moved: true, state: snapshot() };
      }
    }
    return { ok: true, moved: location.href !== beforeUrl, state: snapshot() };
  }

  chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
    if (sender.id !== chrome.runtime.id || !msg?.cmd) return false;
    (async () => {
      if (msg.cmd === 'state') return sendResponse({ ok: true, state: snapshot() });
      if (msg.cmd === 'pause') {
        const v = getVideo();
        if (!v) return sendResponse({ ok: false, why: 'no video on this page' });
        v.pause();
        return sendResponse({ ok: true, state: snapshot() });
      }
      if (msg.cmd === 'play') return sendResponse(await doPlay(msg));
      if (msg.cmd === 'toggle') {
        const v = getVideo();
        if (!v) return sendResponse({ ok: false, why: 'no video on this page' });
        if (v.paused) await Promise.race([v.play().catch(() => {}), sleep(250)]); else v.pause();
        return sendResponse({ ok: true, state: snapshot() });
      }
      if (msg.cmd === 'seek') {
        const v = getVideo();
        if (!v) return sendResponse({ ok: false, why: 'no video on this page' });
        const dur = Number.isFinite(v.duration) && v.duration > 0 ? v.duration : 0;
        let target = v.currentTime;
        if (msg.mode === 'middle' && dur > 0) target = dur / 2;
        else if (msg.mode === 'start') target = 0;
        else if (msg.mode === 'abs') target = Number(msg.seconds) || 0;
        else if (msg.mode === 'rel') target = v.currentTime + (Number(msg.seconds) || 0);
        v.currentTime = Math.max(0, dur > 0 ? Math.min(dur - 1, target) : target);
        return sendResponse({ ok: true, state: snapshot() });
      }
      if (msg.cmd === 'next') return sendResponse(await doNext());
      if (msg.cmd === 'skip_ad') return sendResponse({ ok: true, skipped: trySkipAd(), state: snapshot() });
      if (msg.cmd === 'results') {
        const candidates = await waitForResults(msg.waitMs || 3800);
        return sendResponse({ ok: true, candidates });
      }
      return sendResponse({ ok: false, why: 'unknown cmd' });
    })().catch((e) => sendResponse({ ok: false, why: String(e?.message || e) }));
    return true;
  });

  // Push playback transitions and periodic progress (only while playing) to the background worker.
  let lastReport = 0;
  let lastUrl = location.href;
  let lastPaused = null;
  let attached = null;

  function report(force = false) {
    const now = Date.now();
    const st = snapshot();
    const urlChanged = st.url !== lastUrl;
    const pauseChanged = lastPaused !== st.paused;
    if (!force && !urlChanged && !pauseChanged && (st.paused || now - lastReport < 2000)) return;
    lastReport = now;
    lastUrl = st.url;
    lastPaused = st.paused;
    try { chrome.runtime.sendMessage({ event: 'state', state: st }).catch?.(() => {}); } catch {}
  }

  function bindVideo() {
    const v = getVideo();
    if (!v || v === attached) return;
    attached = v;
    for (const ev of ['play', 'pause', 'ended', 'loadedmetadata']) v.addEventListener(ev, () => report(true));
  }

  window.addEventListener('yt-navigate-finish', () => { if (!chrome.runtime?.id) return; bindVideo(); report(true); });
  const iv = setInterval(() => {
    if (!chrome.runtime?.id) { clearInterval(iv); return; }
    bindVideo();
    if (adShowing()) trySkipAd();
    report(false);
  }, 1500);
  bindVideo();
  setTimeout(() => report(true), 400);
})();
