// Tests intent classification, fuzzy STT matching, history matching, and YouTube candidate scoring across 65+ real wishes.
import { classifyWish, matchHistory, pickBestCandidate, pickForTimeOfDay, scoreCandidate } from '../helper/music.mjs';

const H = [
  { v: 'fD6SzYIRr4c', title: 'Romantic Hits By Jubin Nautiyal | Audio Jukebox | Latest Hindi Romantic Songs | T-Series' },
  { v: 'tjsudPUwqEE', title: 'The Prince Of Romance-ARMAAN MALIK | AUDIO JUKEBOX | Latest Hindi Songs | Romantic Songs |T-Series' },
  { v: 'Dp7HyCCCxwA', title: 'Greatest Hits of Sonu Nigam - Audio Jukebox | Tum Hi Dekho Na, Soniyo, Sapna Jahan | Bollywood Songs' },
  { v: 'M44gF1aUsFg', title: 'Best of ATIF ASLAM Songs | Bollywood Romantic Love Songs | Audio Jukebox | Hindi Hit' },
  { v: 'flMkSxgFeao', title: 'Bakhuda Tumhi Ho | Atif Aslam | Alka Yagnik | Kismat Konnection | 2009' },
  { v: 'Pkh8UtuejGw', title: 'Shawn Mendes, Camila Cabello - Señorita' },
  { v: 'lVnzO7opqNs', title: 'Harry Styles - Matilda (Audio)' },
  { v: 'sPhhZg9v9NU', title: 'Priyanka Chopra - Exotic ft. Pitbull' },
  { v: 'kXHiIxx2atA', title: 'Best of Arijit Singh - Full Album | 50 Super Hit Songs | 3+ Hours Non-Stop' },
  { v: 'r0c1f6XxRQg', title: 'Evergreen Hits of KK (Audio Jukebox) | Remembering the Golden Voice | T Series' },
  { v: 'A3NTY8AjzK8', title: 'Bollywood Sukoon Mix | Non-Stop Soothing Songs | Slow Hindi Songs | T-Series' },
  { v: 'e13IfmMR8_0', title: "Aashiqui Movie All Songs. 90's Hits Songs. Hindi Songs. Jukebox." },
  { v: 'BddP6PYo2gs', title: 'Kesariya - Brahmāstra | Ranbir Kapoor | Alia Bhatt | Pritam | Arijit Singh | Official Video' },
  { v: 'zng0001', title: 'Zingaat - Sairat | Ajay Atul | Official Video | Marathi Song' },
  { v: 'aps0001', title: 'Apsara Aali | Natarang | Ajay Atul | Sonalee Kulkarni | Official Video' },
  { v: 'ved0001', title: 'Ved Tujha | Ved | Riteish Deshmukh | Genelia | Ajay-Atul | Official Video' },
  { v: 'k3t6V_oY-9Q', title: 'HD The Lexus LFA sound' },
  { v: '4fYeBFssQSc', title: 'Best Romantic Songs of Shreya Ghoshal | Top 35 Hindi Love Songs | Nonstop Jukebox' },
];

// 68 real wishes: [wish, expectedType, optionalExpectedSubstringInHistoryMatchOrQuery]
const INTENT_CASES = [
  // Table 3 core wishes
  ['play the music', 'resume'],
  ['play some music', 'resume'],
  ['play', 'resume'],
  ['go on', 'resume'],
  ['continue', 'resume'],
  ['start it again', 'resume'],
  ['resume the music', 'resume'],
  ['unpause', 'resume'],
  ['pause', 'pause'],
  ['pause the music', 'pause'],
  ['stop the music', 'pause'],
  ['stop', 'pause'],
  ['halt the song', 'pause'],
  ['another one', 'next'],
  ['something else', 'next'],
  ['a new song', 'next'],
  ['next', 'next'],
  ['next song', 'next'],
  ['skip', 'next'],
  ['change the song', 'next'],
  ['play it on the home theatre', 'resume'],
  ['play the music on the home theatre [sound: home theatre, starts]', 'resume'],
  ['play the music on the mac [sound: mac]', 'resume'],
  ['play Kesariya on the home theatre [sound: home theatre]', 'play_query', 'kesariya'],
  ['close the music', 'close_music'],
  ['close YouTube', 'close_music'],
  ['close the music tab', 'close_music'],
  ['what is playing?', 'what_playing'],
  ["what's playing right now", 'what_playing'],
  ['which song is this?', 'what_playing'],
  ['which tabs are open?', 'which_tabs'],
  ['what tabs are open', 'which_tabs'],
  ['go to the music tab', 'go_music'],
  ['switch to YouTube', 'go_music'],
  ['close the other tabs', 'close_others'],
  ['Close all other tabs in Chrome except the active one.', 'close_others'],
  ['Close the current tab and switch to the music tab.', 'close_current_go_music'],
  ['open Gmail', 'open_existing', 'Gmail'],
  ['open YouTube', 'open_existing', 'YouTube'],
  ['play from the middle', 'seek'],
  ['go forward 30 seconds', 'seek'],
  ['rewind 2 minutes', 'seek'],
  ['start from the beginning', 'seek'],
  // English songs & artists
  ['play Shape of You by Ed Sheeran', 'play_query', 'shape of you'],
  ['play Blinding Lights', 'play_query', 'blinding lights'],
  ['play Perfect by Ed Sheeran', 'play_query', 'perfect'],
  ['play Matilda', 'play_query', 'matilda'],
  ['play Señorita', 'play_query', 'senorita'],
  ['play Exotic', 'play_query', 'exotic'],
  ['play Coldplay Yellow', 'play_query', 'coldplay yellow'],
  ['play Bohemian Rhapsody by Queen', 'play_query', 'bohemian rhapsody'],
  ['play Linkin Park Numb', 'play_query', 'linkin park numb'],
  // Hindi songs, films, moods
  ['play Kesariya by Arijit Singh', 'play_query', 'kesariya'],
  ['play Tum Hi Ho', 'play_query', 'tum hi ho'],
  ['play Channa Mereya', 'play_query', 'channa mereya'],
  ['play Aashiqui', 'play_query', 'aashiqui'],
  ['play Bekhudi', 'play_query', 'bekhudi'],
  ['play soft music', 'play_query', 'soft music'],
  ['play songs by Jubin Nautiyal', 'play_query', 'jubin nautiyal'],
  ['play Romantic Hits By Jubin Nautiyal', 'play_query', 'jubin nautiyal'],
  ['play LFA', 'play_query', 'lfa'],
  ['play 90s Hindi romantic songs', 'play_query', '90s hindi romantic songs'],
  // Marathi songs & artists
  ['play Zingaat', 'play_query', 'zingat'],
  ['play Apsara Aali', 'play_query', 'apsara aali'],
  ['play Ved Tujha', 'play_query', 'ved tujha'],
  ['play Marathi songs by Ajay Atul', 'play_query', 'ajay atul'],
  // Misheard STT names
  ['play jubin nautial', 'play_query', 'jubin nautiyal'],
  ['play arjit sing', 'play_query', 'arijit singh'],
  ['play baarda tumhi', 'play_query', 'bakhuda tumhi ho'],
  ['play shreya ghosal hits', 'play_query', 'shreya ghoshal'],
  ['play kishor kumaar old songs', 'play_query', 'kishore kumar'],
  ['play sonu nigum', 'play_query', 'sonu nigam'],
  ['play atif aslum', 'play_query', 'atif aslam'],
  ['play darshan rawat', 'play_query', 'darshan raval'],
  ['play seniorita', 'play_query', 'senorita'],
  ['play jhingat from sairat', 'play_query', 'zingat'],
  // Descriptive wishes that MUST go to the worker
  ['play the song from the film with the train and Shah Rukh Khan', 'worker'],
  ['play that sad song where the hero dies in the rain', 'worker'],
  ['recommend a song for a rainy drive', 'worker'],
  ['open my photos', 'worker'],
  ['play kesariya, and I reach my limit', 'worker'],
  ['play music without internet', 'worker'],
];

// Candidate selection test cases (ensure official/jukebox wins over reaction/cover/short/live stream)
const CANDIDATE_CASES = [
  {
    name: 'single song: official video beats reaction, cover, short, and 2-hour jukebox',
    wish: 'play Kesariya by Arijit Singh',
    expected: 'off1',
    cands: [
      { v: 'sht1', title: 'Kesariya #shorts', url: 'https://www.youtube.com/shorts/sht1', channel: 'Fan', seconds: 35 },
      { v: 'rea1', title: 'Foreigner Reaction to Kesariya Arijit Singh', url: 'https://www.youtube.com/watch?v=rea1', channel: 'Reacts', seconds: 540 },
      { v: 'cov1', title: 'Kesariya Cover by Acoustic Singer', url: 'https://www.youtube.com/watch?v=cov1', channel: 'Covers', seconds: 240 },
      { v: 'liv1', title: 'Kesariya 24/7 Live Stream Radio', url: 'https://www.youtube.com/watch?v=liv1', channel: 'Radio', isLive: true, seconds: 0 },
      { v: 'juk1', title: 'Arijit Singh Kesariya & Best Of Jukebox 2 Hours', url: 'https://www.youtube.com/watch?v=juk1', channel: 'Mixes', seconds: 7200 },
      { v: 'off1', title: 'Kesariya - Brahmāstra | Arijit Singh | Official Video', url: 'https://www.youtube.com/watch?v=off1', channel: 'Sony Music India', seconds: 268, isVerified: true },
    ],
  },
  {
    name: 'songs by artist (misheard): jukebox beats single reaction & short',
    wish: 'play songs by jubin nautial',
    expected: 'jukJ',
    cands: [
      { v: 'shtJ', title: 'Jubin Nautiyal Best Status', url: 'https://www.youtube.com/watch?v=shtJ', channel: 'Status', seconds: 30 },
      { v: 'reaJ', title: 'Jubin Nautiyal Interview & Reaction', url: 'https://www.youtube.com/watch?v=reaJ', channel: 'Talks', seconds: 1400 },
      { v: 'sngJ', title: 'Jubin Nautiyal New Song Official Video', url: 'https://www.youtube.com/watch?v=sngJ', channel: 'T-Series', seconds: 230 },
      { v: 'jukJ', title: 'Romantic Hits By Jubin Nautiyal | Audio Jukebox', url: 'https://www.youtube.com/watch?v=jukJ', channel: 'T-Series', seconds: 3600, isVerified: true },
    ],
  },
  {
    name: 'explicit live wish allows live concert',
    wish: 'play Coldplay Fix You live',
    expected: 'livC',
    cands: [
      { v: 'reaC', title: 'Fix You Vocal Coach Reaction', url: 'https://www.youtube.com/watch?v=reaC', channel: 'Coach', seconds: 600 },
      { v: 'livC', title: 'Coldplay - Fix You (Live in São Paulo)', url: 'https://www.youtube.com/watch?v=livC', channel: 'Coldplay', seconds: 310, isVerified: true },
      { v: 'covC', title: 'Fix You Piano Karaoke', url: 'https://www.youtube.com/watch?v=covC', channel: 'Karaoke', seconds: 280 },
    ],
  },
  {
    name: 'explicit cover wish allows cover',
    wish: 'play Shape of You acoustic cover',
    expected: 'covS',
    cands: [
      { v: 'reaS', title: 'Shape of You reaction', url: 'https://www.youtube.com/watch?v=reaS', channel: 'Reacts', seconds: 300 },
      { v: 'covS', title: 'Ed Sheeran - Shape of You (Acoustic Cover)', url: 'https://www.youtube.com/watch?v=covS', channel: 'Covers', seconds: 235 },
    ],
  },
  {
    name: 'Marathi song: official beats remix & short',
    wish: 'play jhingat from sairat',
    expected: 'zinO',
    cands: [
      { v: 'zinR', title: 'Zingaat DJ Remix Bass Boosted', url: 'https://www.youtube.com/watch?v=zinR', channel: 'DJ', seconds: 210 },
      { v: 'zinS', title: 'Zingaat dance #shorts', url: 'https://www.youtube.com/shorts/zinS', channel: 'Dance', seconds: 45 },
      { v: 'zinO', title: 'Zingaat - Sairat | Ajay Atul | Official Video', url: 'https://www.youtube.com/watch?v=zinO', channel: 'Zee Music Marathi', seconds: 236, isVerified: true },
    ],
  },
];

// Fuzzy history matching cases
const HISTORY_CASES = [
  ['play baarda tumhi', 'flMkSxgFeao'],
  ['play jubin nautial', 'fD6SzYIRr4c'],
  ['play songs by jubin nautial', 'fD6SzYIRr4c'],
  ['play Kesariya', 'BddP6PYo2gs'],
  ['play seniorita', 'Pkh8UtuejGw'],
  ['play Aashiqui', 'e13IfmMR8_0'],
  ['play LFA', 'k3t6V_oY-9Q'],
  ['play exotic', 'sPhhZg9v9NU'],
  ['play Matilda', 'lVnzO7opqNs'],
  ['play jhingat', 'zng0001'],
  ['play apsara aali', 'aps0001'],
  ['play ved tujha', 'ved0001'],
  ['play shreya ghosal', '4fYeBFssQSc'],
  ['play sonu nigum', 'Dp7HyCCCxwA'],
  ['play atif aslum', 'M44gF1aUsFg'],
  ['play arjit sing', 'kXHiIxx2atA'],
];

let bad = 0;
const check = (label, ok, detail = '') => { if (!ok) { bad++; console.log(`WRONG  ${label}  ${detail}`); } };

for (const [wish, wantType, wantSub] of INTENT_CASES) {
  const got = classifyWish(wish);
  check(`intent "${wish}"`, got.type === wantType, `got=${got.type} want=${wantType}`);
  if (wantSub) {
    const val = (got.query || got.target || '').toLowerCase();
    check(`value "${wish}"`, val.includes(wantSub.toLowerCase()), `got="${val}" wantSub="${wantSub}"`);
  }
}

for (const tc of CANDIDATE_CASES) {
  const info = classifyWish(tc.wish);
  const best = pickBestCandidate(info, tc.cands);
  check(`score "${tc.name}"`, best?.v === tc.expected, `got=${best?.v} (${best?.score}) want=${tc.expected}`);
}

for (const [wish, wantV] of HISTORY_CASES) {
  const info = classifyWish(wish);
  const m = matchHistory(info, H);
  check(`history "${wish}"`, m?.confident && m?.entry?.v === wantV, `got=${m?.entry?.v} conf=${m?.confident} score=${m?.score} want=${wantV}`);
}

// Verify time-of-day mood picking avoids recent song and non-music titles.
const nightPick = pickForTimeOfDay(H, { nowDate: new Date('2026-12-30T01:00:00'), excludeVideoIds: ['A3NTY8AjzK8'], rng: () => 0 });
check('time-of-day night avoids excluded and non-music', nightPick && nightPick.v !== 'A3NTY8AjzK8' && nightPick.v !== 'k3t6V_oY-9Q', JSON.stringify(nightPick));

console.log(`Tested ${INTENT_CASES.length} intents, ${CANDIDATE_CASES.length} candidate sets, ${HISTORY_CASES.length} fuzzy history matches, 1 mood pick — ${bad ? `${bad} WRONG` : 'all right'}`);
process.exit(bad ? 1 : 0);
