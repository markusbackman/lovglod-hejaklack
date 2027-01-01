// Hejaklack's own parts of the admin page: the face, its colour theme and
// the reaction buttons. The page around them is lovglod-core's web/admin.js, which
// documents what this file exports. The preview runs the simulator's own engine
// (face.js) fed with the device's state, so what you see here is what the
// display shows.
import { Face, SIZE, THEMES, setTheme, MOOD_LABELS } from './face.js';

const $ = id => document.getElementById(id);
const face = new Face();
let ui = null;               // the page's helpers, from init()
let lastSeq = -1;
let themeRev = 0;            // bumped by every pick, so a poll sent before it can tell it is stale
let polledRev = 0;
let sending = 0;             // picks that haven't reached the device yet

// [heading, [event, label] …]
const EVENTS = [
  ['Match', ['goalUs', 'Mål för Löven'], ['goalThem', 'Mål för motståndarna'], ['shotUs', 'Skott av Löven'], ['shotThem', 'Skott av motståndarna'],
    ['penaltyThem', 'Utvisning på motståndarna'], ['penaltyUs', 'Utvisning på Löven'], ['penaltyKilled', 'Utvisning avtjänad'],
    ['walkonIn', 'Här kommer Löven'], ['faceoff', 'Nedsläpp'], ['periodEnd', 'Periodslut'], ['overtimeStart', 'Övertid'], ['shootoutStart', 'Straffar'],
    ['cantLook', 'Vågar inte titta'], ['nails', 'Biter på vantarna'], ['hope', 'Snälla …'],
    ['finalWin', 'Slutsignal, vinst'], ['finalLoss', 'Slutsignal, förlust']],
  ['Beröring', ['tap', 'Tryck'], ['longPress', 'Håll (kram)'], ['lift', 'Lyft upp'], ['putDown', 'Ställ ner'], ['shake', 'Skaka'],
    ['motion', 'Någon rör sig']],
  ['Mellan matcherna', ['smile', 'Ler'], ['wink', 'Blinkar'], ['yawn', 'Gäspar'], ['puck', 'Pucken glider förbi'], ['leaf', 'Ett löv faller'],
    ['snow', 'Fångar en snöflinga'], ['hum', 'Nynnar'], ['fika', 'Fikar'], ['dream', 'Drömmer om matchen'], ['peek', 'Kikar fram'],
    ['scarf', 'Halsduken'], ['cup', 'SM-guldet'], ['retell', 'Berättar om vinsten'], ['love', 'Älskar Löven'], ['morning', 'God morgon'],
    ['hello', 'Hej!'], ['rankUp', 'Klättrar i tabellen'], ['rankDown', 'Tappar i tabellen'], ['welcome', 'Första starten']],
];

const sendEvent = name => ui.act(() => ui.post('/api/event', { name }));

// ── preview ─────────────────────────────────────────────────────────────────
let canvas, g;
let last = performance.now(), clockOffset = 0;
function frame(ts) {
  const dt = Math.min(0.1, (ts - last) / 1000); last = ts;
  face.world.now = new Date(Date.now() + clockOffset);
  face.update(dt);
  g.setTransform(canvas.width / SIZE, 0, 0, canvas.width / SIZE, 0, 0);
  face.render(g);
  requestAnimationFrame(frame);
}
function feedFace(s) {
  const w = { ...s.face, ...s.match };
  const date = s => (s ? new Date(s * 1000) : null);
  face.setWorld({
    net: w.net, held: w.held, tilt: w.tilt, scoreStrip: s.settings.scoreStrip,
    sleepFrom: s.settings.sleepFrom, sleepTo: s.settings.sleepTo,
    last: w.last ? { ...w.last, when: date(w.last.when) } : null,
    next: w.next ? { ...w.next, start: date(w.next.start) } : null,
    table: w.table, live: w.live,
  });
  // Mirror reactions that happened on the device (button, touch, goal).
  if (lastSeq >= 0 && s.eventSeq !== lastSeq && s.lastEvent) face.event(s.lastEvent, {});
  lastSeq = s.eventSeq;
}

// ── theme ───────────────────────────────────────────────────────────────────
function buildThemes() {
  for (const [key, t] of Object.entries(THEMES)) {
    const b = document.createElement('button');
    b.dataset.theme = key;
    b.innerHTML = `<span class="sw" style="background:${t.bg}"><i class="e1" style="background:${t.eye}"></i><i class="e2" style="background:${t.eye}"></i><i class="m" style="background:${t.mouth}"></i></span>${ui.esc(t.name)}`;
    b.addEventListener('click', () => pickTheme(key));
    $('themes').appendChild(b);
  }
}
// A theme goes to the display when it is picked, without the save button.
async function pickTheme(key) {
  showTheme(key);
  themeRev++; sending++;
  try { await ui.post('/api/settings', { theme: key }); }
  catch (e) { ui.toast('Kunde inte byta tema: ' + e.message); }
  sending--;
}
function showTheme(key) {
  setTheme(THEMES[key] || THEMES.klassisk);
  document.querySelectorAll('[data-theme]').forEach(b => {
    b.classList.toggle('on', b.dataset.theme === key);
    b.setAttribute('aria-pressed', b.dataset.theme === key);
  });
}

// ── the page ────────────────────────────────────────────────────────────────
const sections = `
<h2>Tema</h2>
<div class="card"><div class="themes" id="themes"></div></div>`;
const hours = Array.from({ length: 24 }, (_, h) => `<option value="${h}">${String(h).padStart(2, '0')}:00</option>`).join('');
const settings = `
<label for="brightness">Ljusstyrka <output data-for="brightness" data-unit=" %"></output></label>
<input type="range" id="brightness" min="5" max="100">
<label for="nightBrightness">Ljusstyrka när den sover <output data-for="nightBrightness" data-unit=" %" data-zero="släckt"></output></label>
<input type="range" id="nightBrightness" min="0" max="60">
<label for="sleepFrom">Sover mellan</label>
<div class="grid2"><select id="sleepFrom" data-number>${hours}</select><select id="sleepTo" data-number aria-label="Sover till">${hours}</select></div>
<label class="check"><input type="checkbox" id="scoreStrip"> Ställning och matchklocka under ansiktet</label>`;
const advanced = `
<label class="check"><input type="checkbox" id="rotated"> Displayen sitter med USB-C uppåt (vrid bilden 180°)</label>`;
const test = EVENTS.map(([title, ...list], i) => `
<h2>${title}</h2>
<div class="card">${i ? '' : '<p class="note">Spelar upp reaktionen direkt på displayen, oavsett vad som händer i matchen.</p>'}
  <div class="btns">${list.map(([name, label]) => `<button class="ghost" data-event="${name}">${label}</button>`).join('')}</div>
</div>`).join('');

export default {
  hero: '<div class="disc" id="disc" title="Tryck för att testa"><canvas id="preview" width="412" height="412"></canvas></div>',
  sections, settings, advanced, test,
  testTitle: 'Testa ansiktet',
  css: `
.disc{width:260px;height:260px;border-radius:50%;background:#000;box-shadow:0 0 0 8px #0b0b0b,0 0 0 16px var(--g5);overflow:hidden;cursor:pointer;touch-action:manipulation}
.disc canvas{width:100%;height:100%;display:block}
.themes{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:8px}
.themes button{display:flex;gap:10px;align-items:center;text-align:left;background:#fff;color:#000;border-color:var(--line);text-transform:none;letter-spacing:0;font-size:14px;justify-content:flex-start;margin:0;padding:8px 12px}
.themes button.on{border-color:var(--g7);box-shadow:inset 0 0 0 2px var(--g7)}
.sw{position:relative;flex:none;width:36px;height:36px;border-radius:50%}
.sw i{position:absolute;display:block;border-radius:2px}
.sw .e1,.sw .e2{width:6px;height:9px;top:10px}.sw .e1{left:10px}.sw .e2{right:10px}
.sw .m{width:14px;height:5px;left:11px;bottom:9px;border-radius:0 0 7px 7px}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:14px}
.btns:first-child{margin-top:0}
.btns button{margin:0;padding:8px;font-size:13px;letter-spacing:.02em;text-transform:none}`,
  fields: ['brightness', 'nightBrightness', 'sleepFrom', 'sleepTo', 'scoreStrip', 'rotated'],
  eyebrow: 'Ansiktet just nu',
  headline: s => MOOD_LABELS[s.mood] || s.mood,
  lead: s => s.state,
  deviceRows: s => [
    ['Display', ui.esc(s.board)],
    s.psram && ['PSRAM', `${Math.round(s.psram / 1024)} kB ledigt`],
    ['Rendering', `${s.fps.toFixed(0)} fps · ${(s.renderUs / 1000).toFixed(1)} + ${(s.pushUs / 1000).toFixed(1)} ms · ${s.bands} band/ruta`],
    ['Sensorer', ui.esc(s.sensors)],
  ],

  init(page) {
    ui = page;
    canvas = $('preview'); g = canvas.getContext('2d');
    $('disc').addEventListener('click', () => sendEvent('tap'));
    $('scoreStrip').addEventListener('input', () => face.setWorld({ scoreStrip: $('scoreStrip').checked }));
    document.querySelectorAll('[data-event]').forEach(b => b.addEventListener('click', () => sendEvent(b.dataset.event)));
    buildThemes();
    requestAnimationFrame(frame);
  },
  beforePoll() { polledRev = sending ? -1 : themeRev; },
  render(s) {
    clockOffset = s.time * 1000 - Date.now();
    if (polledRev === themeRev) showTheme(s.settings.theme);
    feedFace(s);
  },
};
