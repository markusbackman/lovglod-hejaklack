// Simulator around the face engine: a fake world, a fake clock, buttons for
// every event, pointer gestures on the display, and a scripted whole match.
import { Face, SIZE, MOOD_LABELS, CARDS, COLORS, ROLES, THEMES, setTheme } from './face.js';

const $ = id => document.getElementById(id);
const face = new Face();
window.face = face;                            // poke at it from the console

// ── sim clock: wall clock plus an offset the time-of-day slider sets ────────
let clockOffsetMs = 0;
const now = () => new Date(Date.now() + clockOffsetMs);
function setHour(h) {
    const real = new Date();
    const target = new Date(real);
    const [m, d] = ($('date').value || '').split('-').map(Number);      // empty = today
    if (m && d) target.setMonth(m - 1, d);
    target.setHours(Math.floor(h), Math.floor((h % 1) * 60), Math.round((h * 60 % 1) * 60), 0);
    clockOffsetMs = target - real;
}

// ── facts from the form ─────────────────────────────────────────────────────
function readFacts() {
    const t = now();
    const lastDays = +$('lastDays').value;
    const when = new Date(t); when.setDate(when.getDate() - lastDays); when.setHours(21, 15, 0, 0);
    const us = +$('lastUs').value, them = +$('lastThem').value;
    face.setWorld({
        now: t,
        last: { opp: $('lastOpp').value.toUpperCase(), home: $('lastHome').checked, us, them, when, won: us > them, ot: $('lastOt').checked },
        next: $('nextNone').checked ? null : {
            opp: $('nextOpp').value.toUpperCase(), home: $('nextHome').checked,
            start: new Date(+t + (+$('nextHours').value) * 3600000),
        },
        table: { pos: +$('tablePos').value, points: +$('tablePts').value, played: +$('tableGp').value, teams: 14 },
    });
}
document.querySelectorAll('.facts input').forEach(el => el.addEventListener('input', readFacts));

// ── scenarios between games ─────────────────────────────────────────────────
const SCENARIOS = {
    idle:     () => { $('hour').value = 14; $('lastDays').value = 3; $('lastUs').value = 1; $('lastThem').value = 3; $('nextHours').value = 50; $('nextNone').checked = false; },
    won:      () => { $('hour').value = 18; $('lastDays').value = 1; $('lastUs').value = 4; $('lastThem').value = 2; $('nextHours').value = 50; $('nextNone').checked = false; },
    lost:     () => { $('hour').value = 9;  $('lastDays').value = 0; $('lastUs').value = 1; $('lastThem').value = 3; $('nextHours').value = 50; $('nextNone').checked = false; },
    matchday: () => { $('hour').value = 15; $('lastDays').value = 2; $('nextHours').value = 4; $('nextNone').checked = false; },
    walkon:   () => { $('hour').value = 18.75; $('nextHours').value = 0.045; $('nextNone').checked = false; },
    night:    () => { $('hour').value = 1;  $('nextHours').value = 40; $('nextNone').checked = false; },
    christmas: () => { $('date').value = '12-24'; $('hour').value = 15; $('nextHours').value = 50; $('nextNone').checked = false; },
    newyear:  () => { $('date').value = '12-31'; $('hour').value = 23.995; $('nextHours').value = 50; $('nextNone').checked = false; },
    lucia:    () => { $('date').value = '12-13'; $('hour').value = 8; $('nextHours').value = 50; $('nextNone').checked = false; },
    warmup:   () => { $('hour').value = 18.75; $('nextHours').value = 0.2; $('nextNone').checked = false; },
    summer:   () => { $('hour').value = 12; $('lastDays').value = 90; $('nextNone').checked = true; },
};
document.querySelectorAll('[data-scenario]').forEach(b => b.addEventListener('click', () => {
    stopPlay();
    face.setWorld({ live: null, held: false, net: 'ok' });
    $('date').value = '';
    SCENARIOS[b.dataset.scenario]();
    setHour(+$('hour').value); $('hourLabel').textContent = fmtHour(+$('hour').value);
    readFacts();
    log('ev', `scenario: ${b.textContent}`);
}));
const fmtHour = h => `${String(Math.floor(h)).padStart(2, '0')}:${String(Math.floor((h % 1) * 60)).padStart(2, '0')}`;
$('date').addEventListener('change', () => { setHour(+$('hour').value); readFacts(); });
$('hour').addEventListener('input', () => { setHour(+$('hour').value); $('hourLabel').textContent = fmtHour(+$('hour').value); readFacts(); });


// ── colours: five themes plus a picker per role ─────────────────────────────
const THEME_KEY = 'hejaklack.theme';
let themeName = 'klassisk';
const themesEl = $('themes'), swatchesEl = $('swatches');
for (const [key, t] of Object.entries(THEMES)) {
    const b = document.createElement('button'); b.dataset.theme = key;
    b.innerHTML = `<span class="chip" style="background:${t.bg}"><i class="e e1" style="background:${t.eye}"></i><i class="e e2" style="background:${t.eye}"></i><i class="m" style="background:${t.mouth}"></i></span><span>${t.name}<small>${t.note}</small></span>`;
    b.addEventListener('click', () => applyTheme(key));
    themesEl.appendChild(b);
}
const pickers = {};
for (const [role, label] of Object.entries(ROLES)) {
    const l = document.createElement('label');
    const inp = document.createElement('input'); inp.type = 'color';
    const code = document.createElement('code');
    l.append(inp, document.createTextNode(label), code); swatchesEl.appendChild(l);
    inp.addEventListener('input', () => { COLORS[role] = inp.value; code.textContent = inp.value; markCustom(); });
    pickers[role] = { inp, code };
}
function syncPickers() { for (const role in pickers) { pickers[role].inp.value = COLORS[role]; pickers[role].code.textContent = COLORS[role]; } }
function applyTheme(key, colors) {
    themeName = key;
    setTheme(colors || key);
    syncPickers();
    document.querySelectorAll('[data-theme]').forEach(x => x.classList.toggle('active', x.dataset.theme === key));
    $('themeNote').textContent = colors ? 'egna färger (sparade i webbläsaren)' : THEMES[key].note;
    try { localStorage.setItem(THEME_KEY, JSON.stringify({ key, colors: colors || null })); } catch {}
}
function markCustom() {
    document.querySelectorAll('[data-theme]').forEach(x => x.classList.remove('active'));
    $('themeNote').textContent = 'egna färger (sparade i webbläsaren)';
    const colors = {}; for (const role in ROLES) colors[role] = COLORS[role];
    try { localStorage.setItem(THEME_KEY, JSON.stringify({ key: themeName, colors })); } catch {}
}
$('themeReset').addEventListener('click', () => applyTheme(themeName));
$('themeCopy').addEventListener('click', async () => {
    const colors = {}; for (const role in ROLES) colors[role] = COLORS[role];
    const txt = JSON.stringify(colors, null, 2);
    try { await navigator.clipboard.writeText(txt); $('themeNote').textContent = 'kopierat'; } catch { prompt('Färgerna', txt); }
});
(() => {
    try {
        const saved = JSON.parse(localStorage.getItem(THEME_KEY) || 'null');
        if (saved && THEMES[saved.key]) { applyTheme(saved.key, saved.colors || undefined); return; }
    } catch {}
    applyTheme('klassisk');
})();

// ── the live match ──────────────────────────────────────────────────────────
function startMatch() {
    stopPlay();
    const next = face.world.next || { opp: 'LHF', home: true };
    face.setWorld({ live: { opp: next.opp, home: next.home, us: 0, them: 0, period: 1, clock: 0, state: 'ongoing', pp: null, ppEndsAt: 0 } });
    $('scoreUs').value = 0; $('scoreThem').value = 0; $('period').value = 1; $('clock').value = 0;
    face.event('faceoff');
    log('ev', 'matchen startad');
}
function endMatch() {
    const L = face.world.live; if (!L) return;
    stopPlay();
    $('lastOpp').value = L.opp; $('lastHome').checked = L.home; $('lastUs').value = L.us; $('lastThem').value = L.them;
    $('lastOt').checked = L.period > 3; $('lastDays').value = 0; $('nextHours').value = 48; $('nextNone').checked = false;
    face.setWorld({ live: null });
    readFacts();
    log('ev', 'matchen skriven som senaste resultat');
}
$('startMatch').addEventListener('click', startMatch);
$('endMatch').addEventListener('click', endMatch);

// match events that also change the live state
function matchEvent(name) {
    const L = face.world.live;
    const needLive = ['goalUs', 'goalThem', 'penaltyUs', 'penaltyThem', 'ppEnd', 'periodEnd', 'nextPeriod', 'overtime', 'shootout', 'finalSignal', 'shotUs', 'shotThem', 'faceoff'];
    if (!L && needLive.includes(name)) { startMatch(); return matchEvent(name); }
    switch (name) {
        case 'goalUs': {
            L.us++; $('scoreUs').value = L.us;
            face.event('goalUs', { weight: goalWeightAuto() });
            if (L.state === 'overtime') L.state = 'decided';      // in a shootout it takes the final whistle
            break;
        }
        case 'goalThem':
            L.them++; $('scoreThem').value = L.them; face.event('goalThem');
            if (L.state === 'overtime') L.state = 'decided';      // in a shootout it takes the final whistle
            break;
        case 'penaltyUs':   L.pp = 'them'; L.ppEndsAt = L.clock + 120; face.event('penaltyUs'); break;
        case 'penaltyThem': L.pp = 'us';   L.ppEndsAt = L.clock + 120; face.event('penaltyThem'); break;
        case 'ppEnd':       if (L.pp === 'them') face.event('penaltyKilled'); L.pp = null; break;
        case 'periodEnd':   L.state = 'intermission'; L.pp = null; face.event('periodEnd'); break;
        case 'nextPeriod':  L.state = L.period >= 3 ? 'overtime' : 'ongoing'; L.period = Math.min(5, L.period + 1); L.clock = 0; $('period').value = L.period; face.event('faceoff'); break;
        case 'overtime':    L.state = 'overtime'; L.period = 4; L.clock = 0; L.pp = null; $('period').value = 4; break;
        case 'shootout':    L.state = 'shootout'; L.period = 5; L.clock = 0; L.pp = null; $('period').value = 5; break;
        case 'finalSignal':
            L.state = 'decided'; L.pp = null;
            face.event(L.us > L.them ? 'finalWin' : 'finalLoss');
            break;
        default: face.event(name);
    }
}
// goal weight: the slider unless the match says otherwise (late + tight = heavy)
function goalWeightAuto() {
    const L = face.world.live;
    const manual = +$('goalWeight').value;
    if (!L) return manual;
    if (L.state === 'overtime' || L.state === 'shootout') return 1;
    const diffBefore = L.us - 1 - L.them;
    const late = L.period === 3 ? L.clock / 1200 : (L.period - 1) / 3 * 0.5;
    let w = 0.25 + late * 0.45;
    if (diffBefore === 0) w += 0.2;          // go-ahead goal
    if (diffBefore === -1) w += 0.15;        // equaliser
    if (diffBefore >= 2) w -= 0.2;           // piling on
    return Math.max(manual * 0.5, Math.min(1, w));
}
$('goalWeight').addEventListener('input', () => $('goalWeightLabel').textContent = (+$('goalWeight').value).toFixed(2));

document.querySelectorAll('[data-ev]').forEach(b => b.addEventListener('click', () => {
    const ev = b.dataset.ev;
    if (ev === 'motionL') face.event('motion', { dir: -1 });
    else if (ev === 'motionR') face.event('motion', { dir: 1 });
    else matchEvent(ev);
}));

// manual score / period / clock
$('scoreUs').addEventListener('input', () => { if (face.world.live) face.world.live.us = +$('scoreUs').value; });
$('scoreThem').addEventListener('input', () => { if (face.world.live) face.world.live.them = +$('scoreThem').value; });
$('period').addEventListener('input', () => { if (face.world.live) face.world.live.period = +$('period').value; });
$('clock').addEventListener('input', () => { if (face.world.live) face.world.live.clock = +$('clock').value; });

// ── sensors ─────────────────────────────────────────────────────────────────
$('tilt').addEventListener('input', () => face.setWorld({ tilt: +$('tilt').value }));
$('tiltReset').addEventListener('click', () => { $('tilt').value = 0; face.setWorld({ tilt: 0 }); });

// ── system ──────────────────────────────────────────────────────────────────
document.querySelectorAll('[data-net]').forEach(b => b.addEventListener('click', () => {
    face.setWorld({ net: b.dataset.net, updateProgress: +$('progress').value });
    document.querySelectorAll('[data-net]').forEach(x => x.classList.toggle('active', x === b));
}));
$('progress').addEventListener('input', () => face.setWorld({ updateProgress: +$('progress').value }));

// ── pointer gestures on the display ─────────────────────────────────────────
const bezel = $('bezel');
let ptr = null;
bezel.addEventListener('pointerdown', e => {
    bezel.setPointerCapture(e.pointerId);
    ptr = { x0: e.clientX, y0: e.clientY, t0: performance.now(), lifted: false, long: false, turns: 0, lastDx: 0, shook: false,
            timer: setTimeout(() => { if (ptr && !ptr.lifted) { ptr.long = true; face.event('longPress'); } }, 600) };
});
bezel.addEventListener('pointermove', e => {
    if (!ptr) return;
    const dx = e.clientX - ptr.x0, dy = e.clientY - ptr.y0;
    if (!ptr.lifted && dy < -40 && Math.abs(dx) < 80) { ptr.lifted = true; clearTimeout(ptr.timer); face.event('lift'); }
    if (ptr.lifted) bezel.style.transform = `translateY(${Math.min(0, dy + 40)}px) rotate(${dx / 40}deg)`;
    // shake: quick direction changes
    const vx = e.movementX;
    if (Math.sign(vx) && Math.sign(vx) !== Math.sign(ptr.lastDx) && Math.abs(vx) > 6) { ptr.turns++; ptr.lastDx = vx; }
    if (ptr.turns >= 5 && !ptr.shook) { ptr.shook = true; clearTimeout(ptr.timer); face.event('shake'); }
});
const release = e => {
    if (!ptr) return;
    clearTimeout(ptr.timer);
    if (ptr.lifted) { face.event('putDown'); bezel.style.transform = ''; }
    else if (!ptr.long && !ptr.shook) face.event('tap');
    ptr = null;
};
bezel.addEventListener('pointerup', release);
bezel.addEventListener('pointercancel', release);

// ── display size & zoom ─────────────────────────────────────────────────────
const canvas = $('screen');
const g = canvas.getContext('2d');
function applyDisplay() {
    const px = +$('displaySel').value;
    canvas.width = px; canvas.height = px;
    bezel.style.setProperty('--px', `${px}px`);
    bezel.classList.toggle('pixel', px < 300);
    bezel.style.scale = $('zoom').value;
}
$('displaySel').addEventListener('change', applyDisplay);
$('zoom').addEventListener('input', applyDisplay);
$('scoreStrip').addEventListener('change', () => face.setWorld({ scoreStrip: $('scoreStrip').checked }));

// ── scripted whole match ────────────────────────────────────────────────────
//  Steps keyed by (period, game seconds). The game clock runs at `speed`
//  game-seconds per real second while the puck is in play; intermissions are
//  cut to a few seconds.
const SCRIPTS = {
    win: [
        [1, 190, 'shotUs'], [1, 340, 'shotThem'], [1, 500, 'goalThem'], [1, 720, 'penaltyThem'], [1, 810, 'goalUs'], [1, 830, 'ppEnd'], [1, 1130, 'shotUs'],
        [2, 120, 'shotThem'], [2, 390, 'penaltyUs'], [2, 510, 'ppEnd'], [2, 671, 'goalUs'], [2, 1065, 'goalThem'],
        [3, 240, 'shotUs'], [3, 930, 'shotThem'], [3, 1000, 'shotUs'], [3, 1135, 'goalUs'], [3, 1200, 'finalSignal'],
    ],
    ot: [
        [1, 190, 'shotUs'], [1, 500, 'goalThem'], [1, 810, 'goalUs'],
        [2, 390, 'penaltyUs'], [2, 510, 'ppEnd'], [2, 671, 'goalUs'], [2, 1065, 'goalThem'],
        [3, 240, 'shotUs'], [3, 930, 'shotThem'], [3, 1000, 'shotUs'], [3, 1100, 'shotThem'],
        [4, 60, 'shotThem'], [4, 150, 'goalUs'], [4, 155, 'finalSignal'],
    ],
    loss: [
        [1, 190, 'shotUs'], [1, 500, 'goalThem'], [1, 900, 'shotUs'],
        [2, 300, 'goalUs'], [2, 600, 'penaltyUs'], [2, 690, 'goalThem'], [2, 700, 'ppEnd'],
        [3, 240, 'shotUs'], [3, 700, 'shotUs'], [3, 1120, 'goalThem'], [3, 1200, 'finalSignal'],
    ],
};
let play = null;
function startPlay() {
    startMatch();
    const kind = $('playKind').value;
    play = { steps: SCRIPTS[kind].slice(), speed: +$('playSpeed').value, pauseLeft: 0, finished: false };
    log('ev', `spelar upp: ${$('playKind').selectedOptions[0].textContent}`);
}
function stopPlay() { if (play) { play = null; log('ev', 'uppspelning stoppad'); } }
$('playMatch').addEventListener('click', startPlay);
$('stopPlay').addEventListener('click', stopPlay);

function tickMatch(dt) {
    const L = face.world.live; if (!L) return;
    const speed = play ? play.speed : (+$('playSpeed').value);
    if (L.state === 'ongoing' || L.state === 'overtime') {
        if ($('runClock').checked) {
            L.clock = Math.min(L.state === 'overtime' ? 300 : 1200, L.clock + dt * speed);
            $('clock').value = Math.floor(L.clock);
        }
        if (L.pp && L.clock >= L.ppEndsAt) { if (L.pp === 'them') face.event('penaltyKilled'); L.pp = null; }
    }
    if (!play) return;
    // intermission: short in the sim
    if (L.state === 'intermission') {
        play.pauseLeft -= dt;
        if (play.pauseLeft <= 0) matchEvent(L.period >= 3 ? 'overtime' : 'nextPeriod');
        return;
    }
    if (L.state === 'decided') { if (!play.finished) { play.finished = true; } return; }
    // fire due steps
    while (play.steps.length && play.steps[0][0] === L.period && play.steps[0][1] <= L.clock) {
        const [, , ev] = play.steps.shift();
        matchEvent(ev);
    }
    // end of period with nothing left scheduled in it
    const periodLen = L.state === 'overtime' ? 300 : 1200;
    if (L.clock >= periodLen && L.state !== 'decided') {
        if (play.steps.length && play.steps[0][0] === L.period) return;
        matchEvent('periodEnd');
        play.pauseLeft = Math.max(4, 60 / speed * 6);
    }
}

// ── log & status ────────────────────────────────────────────────────────────
const logEl = $('log');
function log(kind, text) {
    const li = document.createElement('li'); li.className = kind;
    const t = now();
    li.innerHTML = `<span class="t">${String(t.getHours()).padStart(2, '0')}:${String(t.getMinutes()).padStart(2, '0')}:${String(t.getSeconds()).padStart(2, '0')}</span><span>${text}</span>`;
    logEl.prepend(li);
    while (logEl.children.length > 80) logEl.lastChild.remove();
}
const EVENT_LABELS = {
    goalUs: 'MÅL Löven', goalThem: 'mål motståndare', penaltyUs: 'utvisning Löven', penaltyThem: 'utvisning motståndare',
    shotUs: 'skott Löven', shotThem: 'skott motståndare', faceoff: 'nedsläpp', periodEnd: 'periodslut', finalWin: 'slutsignal – vinst',
    finalLoss: 'slutsignal – förlust', tap: 'tryck', longPress: 'håll', lift: 'lyft', putDown: 'nedställd', shake: 'skakad',
    motion: 'rörelse i rummet', yawn: 'gäspning',
    smile: 'ler', wink: 'blinkar', puck: 'pucken glider förbi', leaf: 'ett löv faller',
    snow: 'fångar en snöflinga', hum: 'nynnar', fika: 'fikar', dream: 'drömmer om matchen',
    peek: 'kikar fram', scarf: 'halsduken', cup: 'SM-guldet', retell: 'berättar om vinsten',
    love: 'älskar Löven', morning: 'god morgon', hello: 'hej!', walkonIn: 'här kommer Löven',
    penaltyKilled: 'utvisning avtjänad', rankUp: 'klättrar i tabellen', rankDown: 'tappar i tabellen', welcome: 'första starten',
    overtimeStart: 'övertid', shootoutStart: 'straffar', cantLook: 'vågar inte titta', nails: 'biter på vantarna', hope: 'snälla …',
    soShotUs: 'vår straff', soShotThem: 'deras straff', soGoalUs: 'straffmål Löven', soGoalThem: 'straffmål motståndare',
};
const CARD_LABELS = { live: 'Ställning', last: 'Senast', next: 'Nästa match', table: 'Tabellen' };
face.onChange((kind, d) => {
    if (kind === 'mood') log('mood', `läge → ${MOOD_LABELS[d] || d}`);
    if (kind === 'event') log('ev', EVENT_LABELS[d.name] || d.name);
    if (kind === 'card') { if (d) log('card', `kort: ${CARD_LABELS[d]}`); }
});

// ── frame loop ──────────────────────────────────────────────────────────────
let last = performance.now();
function step(dt) {
    face.world.now = now();
    if (face.world.next && face.world.next.start - face.world.now < -4 * 3600000) readFacts(); // keep "next" in the future-ish
    tickMatch(dt);
    face.update(dt);
}
function draw() {
    g.setTransform(1, 0, 0, 1, 0, 0);
    const k = canvas.width / SIZE;
    g.scale(k, k);
    face.render(g);
}
// Step the simulation by `sec` seconds in small fixed steps and draw, without
// waiting for wall time. For scripted testing from the console.
window.advance = sec => { for (let s = 0; s < sec; s += 1 / 60) step(1 / 60); draw(); return face.mood; };

function frame(ts) {
    const dt = Math.min(1.0, (ts - last) / 1000); last = ts;
    step(dt);
    draw();

    // status
    $('moodLabel').textContent = MOOD_LABELS[face.mood] || face.mood;
    const top = face.acts.filter(a => a.def.priority > 0).map(a => EVENT_LABELS[a.name] || a.name);
    $('actLabel').textContent = top.length ? top[top.length - 1] : '–';
    $('cardLabel').textContent = face.card ? CARD_LABELS[face.card.kind] : '–';
    const L = face.world.live;
    $('clockLabel').textContent = L ? `${L.period <= 3 ? 'P' + L.period : L.period === 4 ? 'OT' : 'STR'} ${Math.floor(L.clock / 60)}:${String(Math.floor(L.clock % 60)).padStart(2, '0')} · ${L.state}` : fmtHour(face.world.now.getHours() + face.world.now.getMinutes() / 60);
    $('clockValue').textContent = L ? `${Math.floor(L.clock / 60)}:${String(Math.floor(L.clock % 60)).padStart(2, '0')}` : '–';
    rafId = 0;
    if (!document.hidden) rafId = requestAnimationFrame(frame);
}
let rafId = 0;
// Hidden tabs get no animation frames; keep time moving with a timer so the
// match script and moods don't freeze while you look at something else.
setInterval(() => { if (document.hidden) frame(performance.now()); }, 250);
document.addEventListener('visibilitychange', () => { if (!document.hidden && !rafId) { last = performance.now(); rafId = requestAnimationFrame(frame); } });

// ── go ──────────────────────────────────────────────────────────────────────
setHour(18); readFacts(); applyDisplay();
(document.fonts?.ready || Promise.resolve()).then(() => { if (!rafId) rafId = requestAnimationFrame(frame); });
log('ev', 'simulatorn igång');
