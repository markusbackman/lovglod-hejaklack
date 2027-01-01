// Admin page for Hejaklack. The preview runs the simulator's own engine
// (face.js, served from the device) fed with the device's world, so what you
// see here is what the display shows — down to the colours you are picking.
import { Face, SIZE, THEMES, ROLES, COLORS, setTheme, MOOD_LABELS } from './face.js';

const $ = id => document.getElementById(id);
const face = new Face();
let state = null;
let lastSeq = -1;
let dirty = false;           // the form has unsaved edits: don't overwrite from polls
let theme = 'klassisk';      // the picked theme; `state` is replaced by every poll
let colourRev = 0;           // bumped by every colour edit, so stale polls and replies can tell
let coloursPending = false;  // a colour edit hasn't reached the device yet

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

// ── helpers ─────────────────────────────────────────────────────────────────
function toast(msg) {
  const t = $('toast'); t.textContent = msg; t.classList.add('on');
  clearTimeout(toast.h); toast.h = setTimeout(() => t.classList.remove('on'), 2200);
}
async function post(url, body) {
  const r = await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: body ? JSON.stringify(body) : '{}' });
  const txt = await r.text();
  if (!r.ok) throw new Error(txt || r.statusText);
  return txt ? JSON.parse(txt) : {};
}
const esc = s => String(s ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const rows = (el, list) => { el.innerHTML = list.filter(Boolean).map(([k, v]) => `<tr><td>${esc(k)}</td><td>${v}</td></tr>`).join(''); };
const pad = n => String(n).padStart(2, '0');
const DAYS = ['sön', 'mån', 'tis', 'ons', 'tor', 'fre', 'lör'];
const when = s => { if (!s) return '—'; const d = new Date(s * 1000); return `${DAYS[d.getDay()]} ${d.getDate()}/${d.getMonth() + 1} ${pad(d.getHours())}:${pad(d.getMinutes())}`; };
const ago = s => { if (s < 90) return `${s} s`; if (s < 5400) return `${Math.round(s / 60)} min`; if (s < 172800) return `${Math.round(s / 3600)} h`; return `${Math.round(s / 86400)} d`; };

// ── preview ─────────────────────────────────────────────────────────────────
const canvas = $('preview'), g = canvas.getContext('2d');
let last = performance.now(), clockOffset = 0;
function frame(ts) {
  const dt = Math.min(0.1, (ts - last) / 1000); last = ts;
  face.world.now = new Date(Date.now() + clockOffset);
  face.update(dt);
  g.setTransform(canvas.width / SIZE, 0, 0, canvas.width / SIZE, 0, 0);
  face.render(g);
  requestAnimationFrame(frame);
}
function feedWorld(w) {
  const date = s => (s ? new Date(s * 1000) : null);
  face.setWorld({
    net: w.net, held: w.held, tilt: w.tilt, scoreStrip: state.settings.scoreStrip,
    sleepFrom: state.settings.sleepFrom, sleepTo: state.settings.sleepTo,
    last: w.last ? { ...w.last, when: date(w.last.when) } : null,
    next: w.next ? { ...w.next, start: date(w.next.start) } : null,
    table: w.table, live: w.live,
  });
  // Mirror reactions that happened on the device (button, touch, goal).
  if (lastSeq >= 0 && state.eventSeq !== lastSeq && state.lastEvent) face.event(state.lastEvent, {});
  lastSeq = state.eventSeq;
}
$('disc').addEventListener('click', () => sendEvent('tap'));

// ── colours ─────────────────────────────────────────────────────────────────
const pickers = {};
function buildColours() {
  const th = $('themes');
  for (const [key, t] of Object.entries(THEMES)) {
    const b = document.createElement('button');
    b.dataset.theme = key;
    b.innerHTML = `<span class="sw" style="background:${t.bg}"><i class="e1" style="background:${t.eye}"></i><i class="e2" style="background:${t.eye}"></i><i class="m" style="background:${t.mouth}"></i></span>${esc(t.name)}`;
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
  try { await post('/api/settings', body); }
  catch (e) { toast('Kunde inte ändra färgerna: ' + e.message); }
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

// ── settings form ───────────────────────────────────────────────────────────
const FIELDS = ['brightness', 'nightBrightness', 'sleepFrom', 'sleepTo', 'goalDelayS', 'scoreStrip', 'rotated', 'name', 'otaSource', 'otaBeta'];
for (const id of ['sleepFrom', 'sleepTo'])
  for (let h = 0; h < 24; h++) $(id).insertAdjacentHTML('beforeend', `<option value="${h}">${pad(h)}:00</option>`);
function showRanges() {
  $('brightnessV').textContent = `${$('brightness').value} %`;
  $('nightBrightnessV').textContent = +$('nightBrightness').value ? `${$('nightBrightness').value} %` : 'släckt';
  $('goalDelaySV').textContent = +$('goalDelayS').value ? `${$('goalDelayS').value} s` : 'av';
}
function fillForm(s) {
  for (const id of FIELDS) {
    const el = $(id);
    if (el.type === 'checkbox') el.checked = !!s[id]; else el.value = s[id];
  }
  $('debugPush').checked = s.debugPush;
  $('pushBox').hidden = !s.debugPush;
  showRanges();
}
function readForm() {
  const out = {};
  for (const id of FIELDS) { const el = $(id); out[id] = el.type === 'checkbox' ? el.checked : (el.type === 'range' || el.tagName === 'SELECT' ? +el.value : el.value); }
  return out;
}
document.querySelectorAll('input,select').forEach(el => el.addEventListener('input', () => {
  if (el.closest('#pushCard') || el.id === 'customColors') return;
  dirty = true; showRanges();
  if (el.id === 'scoreStrip') face.setWorld({ scoreStrip: el.checked });
}));
async function save(msg) {
  try { await post('/api/settings', readForm()); dirty = false; toast(msg || 'Sparat'); poll(); }
  catch (e) { toast('Kunde inte spara: ' + e.message); }
}
$('save').addEventListener('click', () => save());
$('saveOta').addEventListener('click', () => save('Uppdateringskällan sparad'));

// ── events & test mode ──────────────────────────────────────────────────────
async function sendEvent(name) {
  try { await post('/api/event', { name }); } catch (e) { toast(e.message); }
}
for (const [name, label] of EVENTS) {
  const b = document.createElement('button');
  b.textContent = label; b.className = name === 'goalUs' ? 'gold' : 'ghost';
  b.addEventListener('click', () => sendEvent(name));
  $('events').appendChild(b);
}
$('debugPush').addEventListener('change', async () => {
  try { await post('/api/settings', { debugPush: $('debugPush').checked }); $('pushBox').hidden = !$('debugPush').checked; }
  catch (e) { toast(e.message); }
});
$('pushGo').addEventListener('click', async () => {
  const live = {
    us: +$('pUs').value, them: +$('pThem').value, period: +$('pPeriod').value,
    clock: Math.round(+$('pClock').value * 60), state: $('pState').value, pp: $('pPP').value || null,
  };
  try { await post('/api/push', { live }); toast('Matchläget visas'); poll(); } catch (e) { toast(e.message); }
});
$('pushEnd').addEventListener('click', async () => {
  try { await post('/api/push', { end: true }); toast('Tillbaka till SHL'); poll(); } catch (e) { toast(e.message); }
});

// ── plain POST buttons ──────────────────────────────────────────────────────
document.querySelectorAll('[data-post]').forEach(b => b.addEventListener('click', async () => {
  if (b.dataset.confirm && !confirm(b.dataset.confirm)) return;
  try { const r = await post(b.dataset.post); toast(r.msg || 'Klart'); setTimeout(poll, 1500); } catch (e) { toast(e.message); }
}));
$('showDebug').addEventListener('click', async () => {
  const pre = $('debug');
  if (!pre.hidden) { pre.hidden = true; return; }
  pre.textContent = 'Hämtar…'; pre.hidden = false;
  try { pre.textContent = await (await fetch('/api/debug')).text(); } catch (e) { pre.textContent = e.message; }
});

// ── polling ─────────────────────────────────────────────────────────────────
function render(s) {
  const w = s.world;
  $('fw').textContent = `v${s.fw} · ${s.board}`;
  $('eyebrow').textContent = s.name ? `${s.name} · ansiktet just nu` : 'Ansiktet just nu';
  $('mood').textContent = MOOD_LABELS[s.mood] || s.mood;
  $('lead').textContent = s.state + (s.act ? ` · reagerar: ${s.act}` : '');
  const chips = [];
  if (w.live) chips.push('<span class="chip live">LIVE</span>');
  if (s.push) chips.push('<span class="chip">Testläge</span>');
  chips.push(`<span class="chip">${s.rssi} dBm</span>`, `<span class="chip">${s.fps.toFixed(0)} fps</span>`);
  if (!s.timeSynced) chips.push('<span class="chip">Klockan inte satt</span>');
  $('chips').innerHTML = chips.join('');

  const L = w.live, last = w.last, next = w.next, t = w.table;
  rows($('match'), [
    L && ['Live', `<b>${L.home ? 'IFB' : esc(L.opp)} ${L.home ? L.us : L.them} – ${L.home ? L.them : L.us} ${L.home ? esc(L.opp) : 'IFB'}</b> · ${L.state === 'ongoing' ? `P${L.period} ${Math.floor(L.clock / 60)}:${pad(L.clock % 60)}` : L.state}${L.pp ? ` · ${L.pp === 'us' ? 'PP' : 'BP'}` : ''}`],
    ['Nästa match', next ? `${next.home ? 'IFB' : esc(next.opp)} – ${next.home ? esc(next.opp) : 'IFB'} · ${when(next.start)}` : '—'],
    ['Senast', last ? `${last.home ? 'IFB' : esc(last.opp)} ${last.home ? last.us : last.them}–${last.home ? last.them : last.us} ${last.home ? esc(last.opp) : 'IFB'} · ${last.won ? 'vinst' : 'förlust'}${last.ot ? (last.so ? ' (str)' : ' (öt)') : ''}` : '—'],
    ['Tabellen', t ? `${t.pos}:a av ${t.teams} · ${t.points} p på ${t.played} matcher${t.zone ? ` · ${esc(t.zone)}` : ''}` : '—'],
    ['Live-ström', s.shl.sse ? `ansluten · ${s.shl.frames} ramar` : (L ? 'inte ansluten' : 'av (ingen match)')],
    s.shl.error && ['Senaste fel', esc(s.shl.error)],
  ]);
  rows($('device'), [
    ['Firmware', `v${esc(s.fw)}`], ['Display', esc(s.board)], ['IP', `${esc(s.ip)} · hejaklack.local`],
    ['Igång sedan', ago(s.uptime)], ['Minne', `${Math.round(s.heap / 1024)} kB ledigt${s.psram ? ` · PSRAM ${Math.round(s.psram / 1024)} kB` : ''}`],
    ['Rendering', `${(s.renderUs / 1000).toFixed(1)} + ${(s.pushUs / 1000).toFixed(1)} ms · ${s.bands} band/ruta`],
    ['Sensorer', esc(s.sensors)], ['Senaste omstart', esc(s.resetReason)],
  ]);
  rows($('ota'), [
    ['Version', `v${esc(s.fw)}`],
    ['Senaste kontroll', s.ota.result ? `${esc(s.ota.result)}${s.ota.checkedAt ? ' · ' + when(s.ota.checkedAt) : ''}` : 'Ingen ännu'],
    ['Nästa kontroll', s.settings.otaSource ? (s.ota.onTrial ? 'när den nya versionen kvitterats' : `om ${Math.max(0, s.ota.nextInMin)} min`) : 'av'],
  ]);
}

async function poll() {
  try {
    const rev = colourRev, pending = coloursPending;
    const s = await (await fetch('/api/state')).json();
    const first = !state;
    state = s;
    clockOffset = s.time * 1000 - Date.now();
    if (first || !dirty) fillForm(s.settings);
    if (first || (!pending && rev === colourRev)) fillColours(s.settings);
    feedWorld(s.world);
    render(s);
  } catch (e) {
    $('lead').textContent = 'Får inget svar från Hejaklack…';
  }
}

buildColours();
await poll();
requestAnimationFrame(frame);
setInterval(poll, 2000);
