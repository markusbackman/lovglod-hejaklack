// Hejaklack's own parts of the admin page: the face, its colours and the
// reaction buttons. The page around them is lovglod-core's web/admin.js, which
// documents what this file exports. The preview runs the simulator's own engine
// (face.js) fed with the device's state, so what you see here is what the
// display shows, down to the colours you are picking.
import { Face, SIZE, THEMES, ROLES, COLORS, setTheme, MOOD_LABELS } from './face.js';

const $ = id => document.getElementById(id);
const face = new Face();
let ui = null;               // the page's helpers, from init()
let lastSeq = -1;
let theme = 'klassisk';      // the picked theme
let colourRev = 0;           // bumped by every colour edit, so stale polls and replies can tell
let coloursPending = false;  // a colour edit hasn't reached the device yet
let polledRev = 0, polledPending = false;   // what the two were when the last poll was sent

const EVENTS = [
  ['goalUs', 'Mål Löven'], ['goalThem', 'Mål motståndare'], ['shotUs', 'Skott Löven'], ['shotThem', 'Skott motståndare'],
  ['penaltyThem', 'Utvisning motståndare'], ['penaltyUs', 'Utvisning Löven'], ['faceoff', 'Nedsläpp'], ['periodEnd', 'Periodslut'],
  ['finalWin', 'Slutsignal – vinst'], ['finalLoss', 'Slutsignal – förlust'], ['tap', 'Tryck'], ['longPress', 'Håll (kram)'],
  ['lift', 'Lyft upp'], ['putDown', 'Ställ ner'], ['shake', 'Skaka'], ['motion', 'Någon rör sig'], ['yawn', 'Gäspa'],
  ['smile', 'Ler'], ['wink', 'Blinkar'], ['puck', 'Pucken glider förbi'], ['leaf', 'Ett löv faller'],
  ['snow', 'Fångar en snöflinga'], ['hum', 'Nynnar'], ['fika', 'Fikar'], ['dream', 'Drömmer om matchen'],
  ['peek', 'Kikar fram'], ['scarf', 'Halsduken'], ['cup', 'SM-guldet'], ['retell', 'Berättar om vinsten'],
  ['love', 'Älskar Löven'], ['morning', 'God morgon'], ['hello', 'Hej!'], ['walkonIn', 'Här kommer Löven'],
  ['penaltyKilled', 'Utvisning avtjänad'], ['rankUp', 'Klättrar i tabellen'], ['rankDown', 'Tappar i tabellen'], ['welcome', 'Första starten'],
  ['overtimeStart', 'Övertid'], ['shootoutStart', 'Straffar'], ['cantLook', 'Vågar inte titta'], ['nails', 'Biter på vantarna'], ['hope', 'Snälla …'],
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

// ── colours ─────────────────────────────────────────────────────────────────
const pickers = {};
function buildColours() {
  const th = $('themes');
  for (const [key, t] of Object.entries(THEMES)) {
    const b = document.createElement('button');
    b.dataset.theme = key;
    b.innerHTML = `<span class="sw" style="background:${t.bg}"><i class="e1" style="background:${t.eye}"></i><i class="e2" style="background:${t.eye}"></i><i class="m" style="background:${t.mouth}"></i></span>${ui.esc(t.name)}`;
    b.addEventListener('click', () => {
      theme = key; $('customColors').checked = false;
      applyColours(THEMES[key]); coloursChanged();
    });
    th.appendChild(b);
  }
  for (const [role, label] of Object.entries(ROLES)) {
    const l = document.createElement('label');
    const inp = document.createElement('input'); inp.type = 'color';
    const code = document.createElement('code');
    l.append(inp, document.createTextNode(label), code);
    $('roles').appendChild(l);
    inp.addEventListener('input', () => {
      COLORS[role] = inp.value; code.textContent = inp.value;
      $('customColors').checked = true; coloursChanged();
    });
    pickers[role] = { inp, code };
  }
  $('customColors').addEventListener('change', () => {
    if (!$('customColors').checked) applyColours(THEMES[theme] || THEMES.klassisk);
    coloursChanged();
  });
}
// Colours go to the display as they are picked, without the save button. The
// short wait keeps a drag in the colour picker from writing flash on every step.
function coloursChanged() {
  markThemes();
  colourRev++; coloursPending = true;
  clearTimeout(coloursChanged.h); coloursChanged.h = setTimeout(sendColours, 300);
}
async function sendColours() {
  const rev = colourRev;
  const body = { theme, customColors: $('customColors').checked, colors: {} };
  for (const role in pickers) body.colors[role] = pickers[role].inp.value;
  try { await ui.post('/api/settings', body); }
  catch (e) { ui.toast('Kunde inte ändra färgerna: ' + e.message); }
  if (rev === colourRev) coloursPending = false;
}
function fillColours(s) {
  theme = s.theme;
  $('customColors').checked = s.customColors;
  applyColours(s.customColors ? s.colors : (THEMES[theme] || THEMES.klassisk));
  markThemes();
}
function applyColours(c) {
  setTheme(c);
  for (const role in pickers) { pickers[role].inp.value = COLORS[role]; pickers[role].code.textContent = COLORS[role]; }
}
function markThemes() {
  const custom = $('customColors').checked;
  document.querySelectorAll('[data-theme]').forEach(b => b.classList.toggle('on', !custom && b.dataset.theme === theme));
}


// ── the page ────────────────────────────────────────────────────────────────
const sections = `
<h2>Färger</h2>
<div class="card">
  <div class="themes" id="themes"></div>
  <label class="check"><input type="checkbox" id="customColors"> Egna färger (ersätter temat)</label>
  <div class="roles" id="roles"></div>
  <p class="note">Färgerna ändras direkt på displayen och sparas av sig själva.</p>
</div>`;
const hours = Array.from({ length: 24 }, (_, h) => `<option value="${h}">${String(h).padStart(2, '0')}:00</option>`).join('');
const settings = `
<label for="brightness">Ljusstyrka <output data-for="brightness" data-unit=" %"></output></label>
<input type="range" id="brightness" min="5" max="100">
<label for="nightBrightness">Ljusstyrka när den sover <output data-for="nightBrightness" data-unit=" %" data-zero="släckt"></output></label>
<input type="range" id="nightBrightness" min="0" max="60">
<label for="sleepFrom">Sover mellan</label>
<div class="row" style="margin-top:0"><select id="sleepFrom" data-number style="flex:1">${hours}</select><select id="sleepTo" data-number aria-label="Sover till" style="flex:1">${hours}</select></div>
<label class="check"><input type="checkbox" id="scoreStrip"> Ställning och matchklocka under ansiktet</label>
<label class="check"><input type="checkbox" id="rotated"> Displayen sitter med USB-C uppåt (vrid bilden 180°)</label>`;
const test = `
<div class="card">
  <div class="btns" id="events"></div>
  <p class="note">Spelar upp reaktionen direkt på displayen, oavsett vad som händer i matchen.</p>
</div>`;

export default {
  hero: '<div class="disc" id="disc" title="Tryck för att testa"><canvas id="preview" width="412" height="412"></canvas></div>',
  sections, settings, test,
  css: `
.disc{width:260px;height:260px;border-radius:50%;background:#000;box-shadow:0 0 0 8px #0b0b0b,0 0 0 16px var(--g5);overflow:hidden;cursor:pointer;touch-action:manipulation}
.disc canvas{width:100%;height:100%;display:block}
.themes{display:grid;grid-template-columns:repeat(auto-fill,minmax(160px,1fr));gap:8px}
.themes button{display:flex;gap:10px;align-items:center;text-align:left;background:#fff;color:#000;border-color:var(--line);text-transform:none;letter-spacing:0;font-size:14px}
.themes button.on{border-color:var(--g7);box-shadow:inset 0 0 0 2px var(--g7)}
.sw{position:relative;flex:none;width:36px;height:36px;border-radius:50%}
.sw i{position:absolute;display:block;border-radius:2px}
.sw .e1,.sw .e2{width:6px;height:9px;top:10px}.sw .e1{left:10px}.sw .e2{right:10px}
.sw .m{width:14px;height:5px;left:11px;bottom:9px;border-radius:0 0 7px 7px}
.roles{display:grid;grid-template-columns:repeat(auto-fill,minmax(210px,1fr));gap:6px 16px;margin-top:14px}
.roles label{display:flex;align-items:center;gap:10px;margin:0;text-transform:none;letter-spacing:0;font-size:14px;color:#000;font-weight:400}
.roles code{margin-left:auto;color:var(--mut);font-size:12px}`,
  fields: ['brightness', 'nightBrightness', 'sleepFrom', 'sleepTo', 'scoreStrip', 'rotated'],
  eyebrow: 'Ansiktet just nu',
  headline: s => MOOD_LABELS[s.mood] || s.mood,
  lead: s => s.state + (s.act ? ` · reagerar: ${s.act}` : ''),
  chips: s => [`${s.fps.toFixed(0)} fps`],
  deviceRows: s => [
    ['Display', ui.esc(s.board)],
    s.psram && ['PSRAM', `${Math.round(s.psram / 1024)} kB ledigt`],
    ['Rendering', `${(s.renderUs / 1000).toFixed(1)} + ${(s.pushUs / 1000).toFixed(1)} ms · ${s.bands} band/ruta`],
    ['Sensorer', ui.esc(s.sensors)],
  ],

  init(page) {
    ui = page;
    canvas = $('preview'); g = canvas.getContext('2d');
    $('disc').addEventListener('click', () => sendEvent('tap'));
    $('scoreStrip').addEventListener('input', () => face.setWorld({ scoreStrip: $('scoreStrip').checked }));
    for (const [name, label] of EVENTS) {
      const b = document.createElement('button');
      b.textContent = label; b.className = name === 'goalUs' ? 'gold' : 'ghost';
      b.addEventListener('click', () => sendEvent(name));
      $('events').appendChild(b);
    }
    buildColours();
    requestAnimationFrame(frame);
  },
  beforePoll() { polledRev = colourRev; polledPending = coloursPending; },
  render(s) {
    clockOffset = s.time * 1000 - Date.now();
    if (!polledPending && polledRev === colourRev) fillColours(s.settings);
    feedFace(s);
  },
};
