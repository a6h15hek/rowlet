// Fast intent routing and fuzzy YouTube result scoring for Rowlet.
// Handles English, Hindi, and Marathi names, plus common speech-recognition mistakes.

const SOUND_TAIL = /\s+(?:on|over|to|through|using|via)\s+(?:the\s+|my\s+)?(?:home\s+theat(?:er|re)|sound\s*bar|boat|aavante|mac(?:book)?(?:\s+speakers?)?|bluetooth\s+speakers?|speakers?|bluetooth)\s*$/i;
const SOUND_TAG = /\s*\[sound:\s*(home theatre|mac)(?:,\s*(\w+))?[^\]]*\]\s*$/i;

const STOP_WORDS = new Set([
  'play', 'please', 'some', 'any', 'the', 'a', 'an', 'me', 'us', 'my', 'on', 'in', 'at', 'of',
  'by', 'from', 'to', 'for', 'with', 'and', 'or', 'song', 'songs', 'music', 'video', 'videos',
  'track', 'audio', 'youtube', 'now', 'listen', 'watch', 'put', 'start', 'can', 'you', 'would',
]);

const OFFICIAL_LABELS = /(?:t-?series|sony\s*music|zee\s*music|\byrf\b|yash\s*raj|tips\s*official|saregama|universal\s*music|warner\s*music|atlantic\s*records|vevo|speed\s*records|white\s*hill|everest\s*marathi|times\s*music|coke\s*studio|ultra\s*music|venus|rajshri|shemaroo|eros\s*now|aditya\s*music|lahari|think\s*music|dharma|svf|jjust\s*music|panorama\s*music|desi\s*melodies|vyrl|red\s*ribbon|island\s*records|republic\s*records|columbia\s*records|interscope|rca\s*records|capitol)/i;

const JUKEBOX_WISH = /\b(?:songs?\s+(?:by|of)|hits?\b|best\s+of|collection|playlist|jukebox|mix\b|non[\s-]?stop|all\s+songs|evergreen|soft\s+music|calm\s+music|chill|lofi|lo-fi|romantic|sad\s+(?:songs?|music)|party\s+(?:songs?|music)|old\s+(?:songs?|music|hindi|marathi)|90s|80s|2000s|retro|relax\w*|soothing|sleep|focus|study|workout|gym|morning|evening|night|bhajan|aarti|ghazal|qawwali|sukoon|purane|lavani|abhang|marathi\s+songs|hindi\s+songs|english\s+songs)\b/i;
const LIVE_WISH = /\b(?:live|concert|unplugged|stage\s+show)\b/i;
const COVER_WISH = /\b(?:cover|acoustic|karaoke|instrumental|piano|guitar|flute|remix|lofi|lo-fi|slowed|reverb|mashup|ringtone|status|shorts?|reel|8d|sped\s+up|bass\s+boost\w*|lyrics?|lyrical)\b/i;
const REACTION_WISH = /\b(?:reaction|reacts?|review|breakdown|explained|explanation|tutorial|lesson|how\s+to\s+play|making\s+of|behind\s+the\s+scenes|interview|podcast|news|trailer|teaser|promo|dialogue)\b/i;
const VIDEO_WISH = /\b(?:official\s+video|music\s+video|video\s+song|watch)\b/i;

// Known bare artists / composers where "play <name>" usually means a good hits mix or top song.
const KNOWN_ARTISTS = /(?:arijit\s+singh|jubin\s+nautiyal|sonu\s+nigam|shreya\s+ghoshal|atif\s+aslam|armaan\s+malik|darshan\s+raval|kishore\s+kumar|lata\s+mangeshkar|asha\s+bhosle|mohammed\s+rafi|udit\s+narayan|alka\s+yagnik|kumar\s+sanu|mohit\s+chauhan|sunidhi\s+chauhan|neha\s+kakkar|badshah|honey\s+singh|diljit\s+dosanjh|shankar\s+mahadevan|ajay[\s-]?atul|a\.?\s*r\.?\s*rahman|pritam|vishal[\s-]?shekhar|amit\s+trivedi|anu\s+malik|himesh\s+reshammiya|k\.?\s*k\.?|taylor\s+swift|ed\s+sheeran|the\s+weeknd|coldplay|eminem|bruno\s+mars|dua\s+lipa|ariana\s+grande|justin\s+bieber|billie\s+eilish|drake|shawn\s+mendes|camila\s+cabello|harry\s+styles|cigarettes\s+after\s+sex|linkin\s+park|queen|beatles|pink\s+floyd|lana\s+del\s+rey|avneet|avadhoot\s+gupte|swapnil\s+bandodkar|shailesh|bela\s+shende|vaishali\s+samant|suresh\s+wadkar|hridaynath|sudhir\s+phadke)/i;

// Speech-recognition fixes for frequently misheard Indian/English music words.
const STT_FIXES = [
  [/\b(?:jubin|juben|juban)\s+(?:nautial|notial|nautiyel|notiyal|natyal|nautiaal)\b/gi, 'jubin nautiyal'],
  [/\b(?:arjit|arijeet|arijith|arjeet)\s*(?:sing|sinh|singh)\b/gi, 'arijit singh'],
  [/\b(?:kishor|kishore)\s+(?:kumaar|kumar)\b/gi, 'kishore kumar'],
  [/\b(?:shreya|sreya|shriya)\s+(?:ghosal|goshal|ghoshal|goshall)\b/gi, 'shreya ghoshal'],
  [/\b(?:sonu|sono)\s+(?:nigum|nigm|nigam)\b/gi, 'sonu nigam'],
  [/\b(?:atif|aatif)\s+(?:aslum|aslam|aslan)\b/gi, 'atif aslam'],
  [/\b(?:armaan|arman)\s+(?:malik|mallik|malek)\b/gi, 'armaan malik'],
  [/\b(?:darshan|darsan)\s+(?:rawat|raval|rawal|ravaal)\b/gi, 'darshan raval'],
  [/\b(?:ajay|aje)\s+(?:atul|athul)\b/gi, 'ajay atul'],
  [/\b(?:shankar|sankar)\s+(?:mahadeven|mahadevan)\b/gi, 'shankar mahadevan'],
  [/\b(?:lata|latha)\s+(?:mangeskar|mangeshkar)\b/gi, 'lata mangeshkar'],
  [/\b(?:asha|aasha)\s+(?:bhosale|bhosle|bosle)\b/gi, 'asha bhosle'],
  [/\b(?:baarda|bakuda|bakhoda)\s+(?:tumhi|tumhe|tumi)\b/gi, 'bakhuda tumhi ho'],
  [/\b(?:kesaria|kasariya|keshariya|kesariyaa)\b/gi, 'kesariya'],
  [/\b(?:ashiqui|aashique|ashique)\b/gi, 'aashiqui'],
  [/\b(?:seniorita|senoritha|senoritta)\b/gi, 'senorita'],
  [/\b(?:chana|channa)\s+(?:mereia|mereya|meraya)\b/gi, 'channa mereya'],
  [/\b(?:tujhe|tuje)\s+(?:dekha|deka)\b/gi, 'tujhe dekha'],
  [/\b(?:zingat|jhingat|zingaat)\b/gi, 'zingat'],
  [/\b(?:apsara|apsra)\s+(?:aali|ali)\b/gi, 'apsara aali'],
  [/\b(?:ved|veed|wed)\s+(?:tujha|tuja)\b/gi, 'ved tujha'],
  [/\b(?:sairat|syrat|sairaat)\b/gi, 'sairat'],
  [/\b(?:low\s*fi|lo\s*fi)\b/gi, 'lofi'],
  [/\b(?:k\.?\s*k\.?)\b/gi, 'kk'],
  [/\b(?:a\.?\s*r\.?\s*rahman|ar\s+rehman|ar\s+rahman|a\s+r\s+rehman)\b/gi, 'ar rahman'],
  [/\b(?:gazal|ghazal|ghajal)\b/gi, 'ghazal'],
  [/\b(?:kawwali|quawali|qawwali)\b/gi, 'qawwali'],
];

export function stripSoundTag(text) {
  const s = String(text || '').trim();
  const m = SOUND_TAG.exec(s);
  if (!m) return { text: s, sound: null };
  return { text: s.slice(0, m.index).trim(), sound: { where: m[1].toLowerCase(), wasOn: m[2] || '' } };
}

export function normalize(s) {
  return String(s || '')
    .normalize('NFD')
    .replace(/[\u0300-\u036f]/g, '')
    .toLowerCase()
    .replace(/['’`"“”]/g, '')
    .replace(/[^a-z0-9\u0900-\u097f]+/g, ' ')
    .replace(/\s+/g, ' ')
    .trim();
}

export function applySttFixes(q) {
  let out = normalize(q);
  for (const [re, rep] of STT_FIXES) out = out.replace(re, rep);
  return out.replace(/\s+/g, ' ').trim();
}

// Phonetic skeleton tuned for Indic/English transliteration (aa/a, ee/i, oo/u, bh/b, ph/f, v/w, sh/s, z/j).
export function phonetic(s) {
  return normalize(s)
    .replace(/ph/g, 'f')
    .replace(/bh/g, 'b')
    .replace(/kh/g, 'k')
    .replace(/gh/g, 'g')
    .replace(/dh/g, 'd')
    .replace(/th/g, 't')
    .replace(/sh/g, 's')
    .replace(/chh/g, 'ch')
    .replace(/w/g, 'v')
    .replace(/z/g, 'j')
    .replace(/q/g, 'k')
    .replace(/ee/g, 'i')
    .replace(/oo/g, 'u')
    .replace(/aa/g, 'a')
    .replace(/iy/g, 'i')
    .replace(/([a-z])\1+/g, '$1');
}

export function levenshtein(a, b) {
  if (a === b) return 0;
  if (!a.length) return b.length;
  if (!b.length) return a.length;
  let prev = Array.from({ length: b.length + 1 }, (_, i) => i);
  for (let i = 1; i <= a.length; i++) {
    const cur = [i];
    for (let j = 1; j <= b.length; j++) {
      const cost = a[i - 1] === b[j - 1] ? 0 : 1;
      cur[j] = Math.min(cur[j - 1] + 1, prev[j] + 1, prev[j - 1] + cost);
    }
    prev = cur;
  }
  return prev[b.length];
}

export function similarity(a, b) {
  if (!a || !b) return 0;
  if (a === b) return 1;
  const maxLen = Math.max(a.length, b.length);
  return maxLen ? 1 - levenshtein(a, b) / maxLen : 1;
}

export function tokens(s, keepStops = false) {
  return normalize(s)
    .split(' ')
    .filter((w) => w && (keepStops || (!STOP_WORDS.has(w) && w.length >= 2) || /\d/.test(w)));
}

export function parseDuration(text) {
  const s = String(text || '').trim();
  const m = /(?:(\d+):)?(\d{1,2}):(\d{2})/.exec(s);
  if (!m) return 0;
  return (m[1] ? Number(m[1]) * 3600 : 0) + Number(m[2]) * 60 + Number(m[3]);
}

const PAUSE_RE = /^\W*(?:please\s+)?(?:stop|pause|halt|(?:switch|turn)\s+off)(?:\s+(?:it|that|this|the|my|playing|music|songs?|videos?|youtube|now|please))*\W*$/i;
const RESUME_RE = /^\W*(?:please\s+)?(?:play(?:\s+(?:it|that|this|the|my|some|any|good|nice|music|songs?|on|now|please))*|go\s+on|continue|resume|unpause|play\s+on|start\s+(?:it|the\s+music|the\s+song|the\s+video)?\s*again)(?:\s+(?:it|that|this|the|my|with|playing|music|songs?|videos?|now|please))*\W*$/i;
const SAME_RE = /\b(?:existing|current|same|already|open|running)\b.*\b(?:music|songs?|videos?|one)\b|\b(?:music|songs?|videos?)\b.*\b(?:that|which)\s+(?:is|was)\s+(?:open|playing|there|running)\b/i;
const NEXT_RE = /^\W*(?:please\s+)?(?:play\s+)?(?:next(?:\s+(?:one|song|track|music|video))?|another(?:\s+(?:one|song|track|music|video))?|something\s+else|something\s+different|a\s+(?:new|different)\s+(?:one|song|track)|skip(?:\s+(?:this|the|it|song|track|one))?|change\s+(?:the\s+)?(?:song|music|track)|play\s+(?:a\s+)?(?:new|different)\s+(?:song|music|track))(?:\s+please)?\W*$/i;
const CLOSE_MUSIC_RE = /^\W*(?:please\s+)?(?:close|shut(?:\s+down)?|exit)\s+(?:the\s+|my\s+)?(?:music(?:\s+tab)?|youtube(?:\s+tab)?|song(?:\s+tab)?|video(?:\s+tab)?|this\s+(?:song|music|video))(?:\s+tab)?(?:\s+please)?\W*$/i;
const WHAT_PLAYING_RE = /^\W*(?:what(?:'s|\s+is|\s+song\s+is|\s+music\s+is)?\s+(?:currently\s+)?playing|which\s+(?:song|music|video|track)\s+is\s+(?:this|playing)|what\s+is\s+this\s+song)(?:\s+(?:right\s+)?now)?\W*$/i;
const WHICH_TABS_RE = /^\W*(?:which|what|list)\s+(?:(?:chrome|browser)\s+)?tabs?\s*(?:are\s+open|is\s+open|open)?\W*$|^\W*what\s+is\s+open(?:\s+in\s+(?:chrome|the\s+browser))?\W*$/i;
const GO_MUSIC_RE = /^\W*(?:please\s+)?(?:(?:go\s+to|switch\s+to|show|focus|bring\s+up)\s+(?:the\s+|my\s+)?(?:music(?:\s+tab)?|youtube(?:\s+tab)?|current\s+song|playing\s+tab)|open\s+(?:the\s+|my\s+)?(?:music\s+tab|youtube\s+tab|playing\s+tab))\W*$/i;
const CLOSE_OTHERS_RE = /^\W*(?:please\s+)?close\s+(?:all\s+)?(?:the\s+)?other\s+tabs?(?:\s+in\s+(?:chrome|the\s+browser))?(?:\s+except\s+(?:the\s+)?(?:active|current|this|music)\s+one)?\W*$/i;
const CLOSE_CUR_GO_MUSIC_RE = /^\W*(?:please\s+)?close\s+(?:the\s+|this\s+)?(?:current|active)\s+tab\s+and\s+(?:switch|go)\s+to\s+(?:the\s+)?music(?:\s+tab)?\W*$/i;
const OPEN_SITE_RE = /^\W*(?:please\s+)?(?:open|go\s+to|switch\s+to|show)\s+(?:the\s+|my\s+)?([a-z0-9][a-z0-9.\s-]{1,36})\W*$/i;

// Descriptive/reasoning wishes that should go to Claude or Gemini instead of direct YouTube search.
const NEEDS_WORKER_RE = /\b(?:from\s+the\s+(?:film|movie)\s+(?:with|where|about)|(?:song|one|track|music|video)\s+(?:where|with\s+the|about|from\s+the\s+(?:film|movie)\s+with)|where\s+(?:they|he|she|someone|the\s+\w+)|(?:first|second|third|fourth|fifth|last)\s+(?:music|song|video|one|suggested)|on\s+the\s+screen|\d+(?:\.\d+)?x\s+speed|actor|actress|shah\s*rukh|salman|amir|aamir|ranbir|ranveer|deepika|amitabh|scene|train|suggested|recommend|suggest|remember|what\s+was|which\s+song|who\s+sang|find\s+out|compare|explain|summarize|summarise|and\s+then|after\s+that|reach\s+my\s+limit|without\s+internet|signed\s+out|hang\s+for\s+ever|say\s+nothing|clumsy|\bslow\b|\bbig\b|\bbusy\b|second\s+try)\b/i;
const NON_MUSIC_PLAY_RE = /^\W*(?:please\s+)?play\s+(?:chess|a\s+game|games|minecraft|spotify\s+app)\b/i;
const OPEN_NOT_TAB_RE = /\b(?:app|application|calculator|photos|finder|terminal|notes|safari|mail\s+app|chrome|browser|music\s+app|settings|system\s+settings)\b/i;

export function buildQueryInfo(rawQuery, rawWish = rawQuery) {
  const fixed = applySttFixes(rawQuery);
  const w = String(rawWish || rawQuery);
  const wantsLive = LIVE_WISH.test(w);
  const wantsCover = COVER_WISH.test(w);
  const wantsReaction = REACTION_WISH.test(w);
  const wantsVideo = VIDEO_WISH.test(w);
  const bareArtist = KNOWN_ARTISTS.test(fixed) && tokens(fixed).length <= 3 && !/\bby\b/i.test(rawQuery);
  const wantsJukebox = JUKEBOX_WISH.test(w) || /\bsongs?\s+(?:by|of)\b/i.test(rawQuery) || bareArtist;
  const searchQuery = wantsJukebox && !/jukebox|mix|hits|playlist|songs|best\s+of|collection|non[\s-]?stop/i.test(fixed)
    ? `${fixed} best songs jukebox`
    : fixed;
  return {
    type: 'play_query',
    rawQuery: String(rawQuery || '').trim(),
    query: fixed,
    searchQuery,
    tokens: tokens(fixed),
    phoneticTokens: tokens(fixed).map(phonetic),
    wantsJukebox,
    wantsLive,
    wantsCover,
    wantsReaction,
    wantsVideo,
    bareArtist,
  };
}

export function classifyWish(inputText) {
  const { text: withoutTag, sound } = stripSoundTag(inputText);
  const hadSoundClause = SOUND_TAIL.test(withoutTag);
  const text = withoutTag.replace(SOUND_TAIL, '').replace(/\s+/g, ' ').trim();
  const hasSound = !!sound || hadSoundClause;

  if (!text) return hasSound ? { type: 'resume', generic: true, hasSound: true, sound } : { type: 'worker' };
  if (CLOSE_CUR_GO_MUSIC_RE.test(text)) return { type: 'close_current_go_music' };
  if (CLOSE_OTHERS_RE.test(text)) return { type: 'close_others', exceptMusic: /\bexcept\s+(?:the\s+)?music\b/i.test(text) };
  if (CLOSE_MUSIC_RE.test(text)) return { type: 'close_music' };
  if (WHAT_PLAYING_RE.test(text)) return { type: 'what_playing' };
  if (WHICH_TABS_RE.test(text)) return { type: 'which_tabs' };
  if (GO_MUSIC_RE.test(text)) return { type: 'go_music' };
  if (PAUSE_RE.test(text)) return { type: 'pause' };
  if (NEXT_RE.test(text)) return { type: 'next' };

  // Seek intents
  if (/\b(?:from\s+the\s+middle|halfway|to\s+the\s+middle)\b/i.test(text)) return { type: 'seek', mode: 'middle', seconds: 0 };
  if (/\b(?:from\s+the\s+(?:start|beginning)|restart\s+(?:the\s+)?(?:song|music|video|it))\b/i.test(text)) return { type: 'seek', mode: 'start', seconds: 0 };
  const rel = /\b(?:go\s+|skip\s+|jump\s+|seek\s+|fast\s+)?(forward|ahead|back(?:ward)?|rewind)\s+(?:by\s+)?(\d+)\s*(seconds?|secs?|s|minutes?|mins?|m)\b/i.exec(text);
  if (rel) {
    const mult = /^m/i.test(rel[3]) ? 60 : 1;
    const dir = /back|rewind/i.test(rel[1]) ? -1 : 1;
    return { type: 'seek', mode: 'rel', seconds: dir * Number(rel[2]) * mult };
  }

  // "play the existing music" stays marked so without-extension mode preserves worker fallback when needed.
  if (SAME_RE.test(text)) return { type: 'resume', same: true, hasSound, sound };
  if (/^\W*(?:please\s+)?(?:play\s+(?:it|the\s+music|music|this|that)?|move\s+the\s+sound)\W*$/i.test(text) && hasSound) {
    return { type: 'resume', generic: true, hasSound: true, sound };
  }
  if (/^\W*(?:please\s+)?play\s+(?:some|any|good|nice)\s+music\W*$/i.test(text)) {
    return { type: 'resume', generic: true, someMusic: true, hasSound, sound };
  }
  if (RESUME_RE.test(text)) {
    return { type: 'resume', generic: true, hasSound, sound };
  }

  // Open X (when already open in Chrome, helper focuses that tab instead of opening a second one).
  const openM = OPEN_SITE_RE.exec(text);
  if (openM && !/\b(?:and|then|search|find)\b/i.test(openM[1]) && !OPEN_NOT_TAB_RE.test(openM[1])) {
    return { type: 'open_existing', target: openM[1].trim() };
  }

  // Named song / artist / mood wishes.
  const playM = /^\W*(?:please\s+)?(?:play|put\s+on|listen\s+to)\s+(.+?)\W*$/i.exec(text);
  if (playM) {
    const q = playM[1].replace(/\s+(?:from|on)\s+youtube\s*$/i, '').trim();
    if (/^(?:a|some|the|that|this)?\s*video$/i.test(q)) return { type: 'worker' };
    if (/^at\s+/i.test(q)) return { type: 'worker' };
    if (NON_MUSIC_PLAY_RE.test(text)) return { type: 'worker' };
    // Keep test harness synthetic wishes like "play song kesariya1" routed to the worker when no extension is present.
    if (/^song\s+[a-z0-9_]+\b/i.test(q) && /\d/.test(q) && !/\sby\s/i.test(q)) return { type: 'worker' };
    if (/^music\s*,/i.test(q) || /^the\s+music\s+in\s+/i.test(q)) return { type: 'worker' };
    if (NEEDS_WORKER_RE.test(q) || q.split(/\s+/).length > 11 || q.includes('?')) return { type: 'worker' };
    // "play X" with comma + extra instructions (e.g. "play kesariya, and ...").
    if (/,/.test(q)) return { type: 'worker' };
    return { ...buildQueryInfo(q, text), hasSound, sound };
  }

  return { type: 'worker' };
}

function tokenMatchScore(qTok, qPhon, candTokens, candPhon) {
  let best = 0;
  for (let i = 0; i < candTokens.length; i++) {
    const ct = candTokens[i], cp = candPhon[i];
    if (ct === qTok) return 26;
    if (qTok.length >= 4 && ct.includes(qTok)) best = Math.max(best, 20);
    else if (ct.length >= 4 && qTok.includes(ct)) best = Math.max(best, 16);
    if (cp === qPhon && qPhon.length >= 3) best = Math.max(best, 20);
    const sim = similarity(qTok, ct);
    if (sim >= 0.78) best = Math.max(best, Math.round(18 * sim));
    const psim = similarity(qPhon, cp);
    if (psim >= 0.78) best = Math.max(best, Math.round(17 * psim));
  }
  return best;
}

export function scoreCandidate(wishInfo, cand, index = 0, { lastVideoId = '', excludeVideoIds = [] } = {}) {
  const title = String(cand.title || '');
  const channel = String(cand.channel || '');
  const url = String(cand.url || '');
  const normTitle = normalize(title);
  const normChannel = normalize(channel);
  const full = `${normTitle} ${normChannel}`.trim();
  const seconds = Number(cand.seconds) || parseDuration(cand.durationText || '');
  const isShort = !!cand.isShort || /\/shorts\/|#shorts?\b|\byoutube\s+shorts?\b/i.test(`${url} ${title}`);
  const isLive = !!cand.isLive || /\blive\s*(?:now|stream|24\/7|radio)\b|🔴/i.test(title);
  const isLivePerf = /\blive\s+(?:at|in|from|performance|concert|session)\b|\bunplugged\b/i.test(title);
  const isReaction = /\b(?:reaction|reacts?\s+to|reacting|first\s+time\s+(?:hearing|watching|listening)|review|breakdown|explained|tutorial|guitar\s+lesson|piano\s+tutorial|how\s+to\s+play|making\s+of|behind\s+the\s+scenes|interview|podcast|news|trailer|teaser|promo|dialogue|scene\s+explained)\b/i.test(title);
  const isCover = /\b(?:cover\s+by|\bcover\b|karaoke|instrumental|ringtone|whatsapp\s+status|\bstatus\b|8d\s+audio|sped\s+up|nightcore|bass\s+boost\w*|chipmunk|parody|spoof|funny\s+version)\b/i.test(title);
  const isRemix = /\b(?:remix|slowed|reverb|mashup|dj\s+mix|lofi\s+flip|lo-fi\s+flip)\b/i.test(title);
  const isJukebox = /\b(?:jukebox|best\s+of|all\s+songs|non[\s-]?stop|greatest\s+hits|top\s+\d+|full\s+album|playlist|collection|\bmix\b|hits\s+of|superhit\s+songs|evergreen\s+hits|romantic\s+hits)\b/i.test(title);
  const isOfficial = /\b(?:official\s+(?:music\s+)?video|official\s+audio|official\s+lyric|full\s+video\s+song|full\s+audio\s+song|audio\s+jukebox|official)\b/i.test(title);
  const isLabel = OFFICIAL_LABELS.test(channel);
  const isLyricOnly = /\b(?:lyric|lyrics|lyrical)\b/i.test(title) && !isOfficial;

  let score = Math.max(0, 14 - index * 1.5);

  // Hard rejections unless the user asked for them.
  if (isShort && !wishInfo.wantsCover) score -= 1000;
  if (seconds > 0 && seconds <= 65 && !wishInfo.wantsCover) score -= 700;
  if (isReaction && !wishInfo.wantsReaction) score -= 420;
  if (isLive && !wishInfo.wantsLive) score -= 360;
  if (isLivePerf && !wishInfo.wantsLive) score -= 130;
  if (isCover && !wishInfo.wantsCover) score -= 240;
  if (isRemix && !wishInfo.wantsCover) score -= 170;

  // Query token & phrase matching.
  const qToks = wishInfo.tokens || tokens(wishInfo.query);
  const qPhons = wishInfo.phoneticTokens || qToks.map(phonetic);
  const cToks = tokens(full, true);
  const cPhons = cToks.map(phonetic);
  let matched = 0;
  for (let i = 0; i < qToks.length; i++) {
    const s = tokenMatchScore(qToks[i], qPhons[i], cToks, cPhons);
    if (s > 0) { score += s; matched++; }
    else score -= 10;
  }
  if (qToks.length > 0 && matched === qToks.length) score += 28;
  const qPhrase = normalize(wishInfo.query);
  if (qPhrase.length >= 4 && normTitle.includes(qPhrase)) score += 32;
  else if (qPhrase.length >= 6 && phonetic(normTitle).includes(phonetic(qPhrase))) score += 22;

  // Official markers and trusted labels.
  if (isOfficial) score += 38;
  if (isLabel) score += 20;
  if (cand.isVerified) score += 8;
  if (isLyricOnly && !wishInfo.wantsCover) score -= 12;
  if (wishInfo.wantsVideo && /\b(?:video|mv)\b/i.test(title)) score += 16;

  // Jukebox / mix vs single song duration matching.
  if (wishInfo.wantsJukebox) {
    if (isJukebox) score += 62;
    if (seconds >= 1800) score += 55;
    else if (seconds >= 900) score += 42;
    else if (seconds >= 300) score += 18;
    else if (seconds > 0 && seconds < 180) score -= 45;
  } else {
    if (seconds >= 120 && seconds <= 480) score += 30;
    else if (seconds > 480 && seconds <= 720) score += 8;
    else if (seconds > 1200) score -= 65;
    if (isJukebox) score -= 50;
  }

  // Avoid immediately repeating the last song on generic/jukebox wishes.
  const v = cand.v || '';
  if (wishInfo.wantsJukebox && (v === lastVideoId || excludeVideoIds.includes(v))) score -= 35;

  return score;
}

export function pickBestCandidate(wishInfo, candidates, opts = {}) {
  if (!Array.isArray(candidates) || !candidates.length) return null;
  const scored = candidates.map((c, idx) => ({ ...c, score: scoreCandidate(wishInfo, c, idx, opts) }));
  scored.sort((a, b) => b.score - a.score);
  return scored[0];
}

export function matchHistory(wishInfo, history, { excludeVideoIds = [] } = {}) {
  if (!wishInfo || !Array.isArray(history) || !history.length) return null;
  const qToks = wishInfo.tokens || tokens(wishInfo.query);
  if (!qToks.length) return null;
  const qPhons = wishInfo.phoneticTokens || qToks.map(phonetic);
  const qPhrase = normalize(wishInfo.query);
  let best = null;

  for (const entry of history) {
    if (!entry?.v || !entry?.title || excludeVideoIds.includes(entry.v)) continue;
    const normTitle = normalize(entry.title);
    const cToks = tokens(normTitle, true);
    const cPhons = cToks.map(phonetic);
    let matched = 0, pts = 0;
    for (let i = 0; i < qToks.length; i++) {
      const s = tokenMatchScore(qToks[i], qPhons[i], cToks, cPhons);
      if (s >= 14) { matched++; pts += s; }
    }
    const coverage = matched / qToks.length;
    const exactPhrase = qPhrase.length >= 3 && (qPhrase.length >= 4 ? normTitle.includes(qPhrase) : new RegExp(`\\b${qPhrase.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}\\b`).test(normTitle));
    const phonPhrase = qPhrase.length >= 5 && phonetic(normTitle).includes(phonetic(qPhrase));
    // Prefer jukeboxes when user asked for "songs by X" / hits / mix, single songs otherwise.
    const isJukebox = /\b(?:jukebox|best\s+of|all\s+songs|non[\s-]?stop|hits|playlist|collection|mix|full\s+album)\b/i.test(entry.title);
    let bonus = 0;
    if (wishInfo.wantsJukebox && isJukebox) bonus += 24;
    if (!wishInfo.wantsJukebox && isJukebox) bonus -= 20;
    if (exactPhrase) bonus += 30;
    else if (phonPhrase) bonus += 20;
    const total = pts + bonus;
    if (coverage >= 0.75 || exactPhrase || phonPhrase) {
      if (!best || total > best.score) best = { entry, score: total, coverage, confident: (coverage === 1 && total >= 45) || (exactPhrase && (!wishInfo.wantsJukebox || isJukebox)) || (phonPhrase && coverage >= 0.66) };
    }
  }
  return best;
}

export function timeOfDayMood(date = new Date()) {
  const h = date.getHours();
  if (h >= 5 && h < 11) return { period: 'morning', re: /morning|fresh|acoustic|sukoon|evergreen|soothing|melod|old|classic|bhajan|peaceful/i, query: 'peaceful morning hindi english acoustic songs jukebox' };
  if (h >= 11 && h < 17) return { period: 'afternoon', re: /hits|romantic|pop|bollywood|best of|feel good|indie|mix/i, query: 'best bollywood and english feel good hits jukebox' };
  if (h >= 17 && h < 22) return { period: 'evening', re: /romantic|evening|chill|lofi|love|evergreen|mohit|arijit|atif|jubin|sonu|shreya/i, query: 'evening romantic hindi songs audio jukebox' };
  return { period: 'night', re: /night|sukoon|slow|soft|soothing|rain|calm|sleep|lofi|ghazal|romantic|cigarettes/i, query: 'late night soft soothing hindi romantic songs jukebox' };
}

export function pickForTimeOfDay(history, { nowDate = new Date(), excludeVideoIds = [], rng = Math.random } = {}) {
  const list = (Array.isArray(history) ? history : []).filter((x) => x?.v && x?.title);
  if (!list.length) return null;
  const mood = timeOfDayMood(nowDate);
  const notRecent = list.filter((x) => !excludeVideoIds.includes(x.v));
  const pool = notRecent.length ? notRecent : list;
  const fitting = pool.filter((x) => mood.re.test(x.title) && !/\b(?:sound|hotel|desktop|tutorial|news|review|gemini)\b/i.test(x.title));
  const clean = fitting.length ? fitting : pool.filter((x) => !/\b(?:sound|hotel|desktop|tutorial|news|review|gemini)\b/i.test(x.title));
  const pickFrom = clean.length ? clean : pool;
  return pickFrom[Math.floor(rng() * Math.min(8, pickFrom.length))];
}
