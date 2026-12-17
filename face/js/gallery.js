// Renders one Face per mood/act/card into a grid of small displays, each
// stepped to a representative moment. Toggle "animera" to let them all run.
import { Face, SIZE, MOODS, MOOD_LABELS, THEMES, setTheme } from './face.js';

const T = new Date(); T.setHours(18, 0, 0, 0);
const at = (h) => { const d = new Date(T); d.setHours(h, 0, 0, 0); return d; };
const daysAgo = n => { const d = new Date(T); d.setDate(d.getDate() - n); return d; };
const inHours = h => new Date(+T + h * 3600000);

const BASE = {
    now: T,
    last: { opp: 'SAIK', home: false, us: 4, them: 2, when: daysAgo(1), won: true, ot: false },
    next: { opp: 'LHF', home: true, start: inHours(50) },
    table: { pos: 3, teams: 14, points: 24, played: 12 },
    live: null, net: 'ok', held: false, tilt: 0,
};
const live = (over) => ({ opp: 'LHF', home: true, us: 1, them: 1, period: 2, clock: 600, state: 'ongoing', pp: null, ...over });

// [section, caption, note, world patch, setup(face), seconds to advance]
const SCENES = [
    ['Mellan matcherna'],
    ['Vardag', 'blinkar, tittar runt', { last: { ...BASE.last, won: false, when: daysAgo(3) } }, null, 1],
    ['Vann senast', 'till nästa nedsläpp', {}, null, 1],
    ['Förlorade senast', 'tolv timmar', { last: { ...BASE.last, won: false, us: 1, them: 3, when: daysAgo(0) } }, null, 1],
    ['Sömnig', 'sen kväll', { now: at(23) }, f => { f.world.sleepFrom = 24; }, 1],
    ['Sover', 'natt', { now: at(2) }, null, 1],
    ['Gäspar', 'sömnig', { now: at(23) }, f => { f.world.sleepFrom = 24; f.event('yawn'); }, 1.2],
    ['Matchdag', 'match ikväll', { now: at(15), next: { ...BASE.next, start: at(19) } }, null, 1],
    ['Intåg', 'minuter före nedsläpp', { now: at(18), next: { ...BASE.next, start: inHours(0.05) } }, null, 1],
    ['Vaknar', 'rörelse i rummet', { now: at(2) }, f => f.event('motion', { dir: 1 }), 0.9],
    ['Sommaruppehåll', 'ingen nästa match', { next: null, last: { ...BASE.last, when: daysAgo(90) } }, null, 1],

    ['Under matchen'],
    ['Nedsläpp', 'blicken på pucken', { live: live({ us: 0, them: 0, period: 1, clock: 0 }) }, f => f.event('faceoff'), 0.8],
    ['Match pågår', 'lika, följer pucken', { live: live() }, null, 1],
    ['Leder', '', { live: live({ us: 2 }) }, null, 1],
    ['Ligger under', '', { live: live({ them: 2 }) }, null, 1],
    ['Slutspurt', 'tredje, tajt', { live: live({ period: 3, clock: 1080 }) }, null, 1],
    ['Powerplay', 'motståndaren utvisad', { live: live({ pp: 'us' }) }, null, 1],
    ['Boxplay', 'Löven utvisade', { live: live({ pp: 'them' }) }, null, 1],
    ['Paus', '', { live: live({ state: 'intermission' }) }, null, 1],
    ['Övertid', '', { live: live({ state: 'overtime', period: 4, clock: 100 }) }, null, 1],
    ['Straffar', '', { live: live({ state: 'shootout', period: 5 }) }, null, 1],

    ['Händelser'],
    ['Skott Löven', 'förväntansfull', { live: live() }, f => f.event('shotUs'), 0.9],
    ['Skott motståndare', 'orolig', { live: live() }, f => f.event('shotThem'), 1.2],
    ['Mål! – ögonblicket', '0,5 s', { live: live({ us: 2 }) }, f => f.event('goalUs', { weight: 0.5 }), 0.5],
    ['Mål! – jubel', 'stjärnögon, konfetti', { live: live({ us: 2 }) }, f => f.event('goalUs', { weight: 0.5 }), 2.5],
    ['Mål! – avgörande', 'vikt 1,0', { live: live({ us: 2, period: 3, clock: 1150 }) }, f => f.event('goalUs', { weight: 1 }), 3],
    ['Motståndarmål – chock', '0,5 s', { live: live({ them: 2 }) }, f => f.event('goalThem'), 0.5],
    ['Motståndarmål – suck', '3 s', { live: live({ them: 2 }) }, f => f.event('goalThem'), 3],
    ['Utvisning Löven', 'sur', { live: live({ pp: 'them' }) }, f => f.event('penaltyUs'), 1],
    ['Utvisning motståndare', 'flin', { live: live({ pp: 'us' }) }, f => f.event('penaltyThem'), 1],
    ['Periodslut', 'pust', { live: live({ state: 'intermission' }) }, f => f.event('periodEnd'), 1.2],
    ['Slutsignal – vinst', '', { live: live({ us: 3, them: 2, state: 'decided' }) }, f => f.event('finalWin'), 2],
    ['Segerdans', 'en halvtimme', { live: live({ us: 3, them: 2, state: 'decided' }) }, null, 5],
    ['Slutsignal – förlust', '', { live: live({ us: 1, them: 3, state: 'decided' }) }, f => f.event('finalLoss'), 3],
    ['Förlust', 'efter slutsignalen', { live: live({ us: 1, them: 3, state: 'decided' }) }, null, 8],

    ['Beröring och rörelse'],
    ['Tryck – killad', '', {}, f => f.event('tap'), 0.5],
    ['Håll – kram', 'hjärtögon', {}, f => f.event('longPress'), 1.2],
    ['Lyft upp', 'överraskad', {}, f => f.event('lift'), 0.4],
    ['Upplyft', 'tittar sig omkring', { held: true }, null, 3],
    ['Nedställd', 'puh', {}, f => { f.event('lift'); f.update(1.2); f.event('putDown'); }, 0.8],
    ['Skakad', 'snurriga ögon', {}, f => f.event('shake'), 1],
    ['Rörelse till vänster', 'tittar dit', {}, f => f.event('motion', { dir: -1 }), 0.8],
    ['Lutad', 'ögonen följer tyngden', { tilt: 0.7 }, null, 1],

    ['Korten (tryck)'],
    ['Ställning', 'under match', { live: live({ us: 2, period: 2, clock: 754, pp: 'us' }) }, f => f.event('tap'), 1.5],
    ['Senast', '', {}, f => f.event('tap'), 1.5],
    ['Nästa match', '', {}, f => { f.event('tap'); f.update(0.5); f.event('tap'); }, 1.5],
    ['Tabellen', '', {}, f => { f.event('tap'); f.update(0.5); f.event('tap'); f.update(0.5); f.event('tap'); }, 1.5],

    ['System'],
    ['Startar', '', { net: 'boot' }, null, 1.2],
    ['Setup', 'inget wifi sparat', { net: 'portal' }, null, 1],
    ['Ansluter', '', { net: 'connecting' }, null, 1],
    ['Ingen data', 'shl.se svarar inte', { net: 'nodata' }, null, 1],
    ['Uppdaterar', '', { net: 'updating', updateProgress: 0.62 }, null, 1],
];

const gallery = document.getElementById('gallery');
const faces = [];
for (const scene of SCENES) {
    if (scene.length === 1) { const h = document.createElement('h2'); h.textContent = scene[0]; gallery.appendChild(h); continue; }
    const [caption, note, patch, setup, secs] = scene;
    const f = new Face();
    f.setWorld({ ...BASE, ...patch });
    f.t = 0.37;                                      // off the blink/glance schedule
    f.nextBlink = 1e9; f.nextGlance = 1e9;           // no stray blinks in the stills
    f.update(0.016);
    if (setup) setup(f);
    for (let s = 0; s < secs; s += 1 / 60) f.update(1 / 60);

    const fig = document.createElement('figure');
    const c = document.createElement('canvas'); c.width = 412; c.height = 412;
    fig.appendChild(c);
    const cap = document.createElement('figcaption'); cap.textContent = caption;
    const sm = document.createElement('small'); sm.textContent = note || MOOD_LABELS[f.mood] || '';
    cap.appendChild(sm); fig.appendChild(cap); gallery.appendChild(fig);
    faces.push({ f, g: c.getContext('2d') });
}

function drawAll() { for (const { f, g } of faces) { g.setTransform(1, 0, 0, 1, 0, 0); f.render(g); } }
(document.fonts?.ready || Promise.resolve()).then(drawAll);

const themeSel = document.getElementById('theme');
for (const [key, t] of Object.entries(THEMES)) { const o = document.createElement('option'); o.value = key; o.textContent = t.name; themeSel.appendChild(o); }
themeSel.addEventListener('change', () => { setTheme(themeSel.value); drawAll(); });

const animate = document.getElementById('animate');
let last = performance.now();
function loop(ts) {
    const dt = Math.min(0.1, (ts - last) / 1000); last = ts;
    if (animate.checked) { for (const { f } of faces) { f.nextBlink = Math.min(f.nextBlink, f.t + 2); f.nextGlance = Math.min(f.nextGlance, f.t + 3); f.update(dt); } drawAll(); }
    requestAnimationFrame(loop);
}
requestAnimationFrame(loop);
