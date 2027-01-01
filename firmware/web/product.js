// Hejaklack's own parts of the admin page: what LövGlöd's page has no row for.
// The page around them is lovglod-core's web/admin.js, which documents what
// this file exports.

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

// Same keys and names as THEMES in face.js.
const THEMES = { klassisk: 'Klassisk', guld: 'SM-guld 1987', gront: 'Grönt', vitt: 'Vitt', visir: 'Grönt visir' };

const options = list => list.map(([value, label]) => `<option value="${value}">${label}</option>`).join('');
const hours = options(Array.from({ length: 24 }, (_, h) => [h, `${String(h).padStart(2, '0')}:00`]));

export default {
  settings: `
<label for="theme">Tema</label>
<select id="theme">${options(Object.entries(THEMES))}</select>
<label for="sleepFrom">Sover mellan</label>
<div class="grid2"><select id="sleepFrom" data-number>${hours}</select><select id="sleepTo" data-number aria-label="Sover till">${hours}</select></div>
<label for="nightBrightness">Ljusstyrka när den sover <output data-for="nightBrightness" data-unit=" %" data-zero="släckt"></output></label>
<input type="range" id="nightBrightness" min="0" max="60">
<label class="check"><input type="checkbox" id="scoreStrip"> Ställning och matchklocka under ansiktet</label>
<label for="brightness">Ljusstyrka <output data-for="brightness" data-unit=" %"></output></label>
<input type="range" id="brightness" min="5" max="100">`,
  advanced: `
<label class="check"><input type="checkbox" id="rotated"> Displayen sitter med USB-C uppåt (vrid bilden 180°)</label>`,
  fields: ['theme', 'sleepFrom', 'sleepTo', 'nightBrightness', 'scoreStrip', 'brightness', 'rotated'],

  testTitle: 'Testa ansiktet',
  test: EVENTS.map(([title, ...list], i) => `
<h2>${title}</h2>
<div class="card">${i ? '' : '<p class="note">Spelar upp reaktionen direkt på displayen, oavsett vad som händer i matchen.</p>'}
  <div class="btns">${list.map(([name, label]) => `<button class="ghost" data-event="${name}">${label}</button>`).join('')}</div>
</div>`).join(''),
  css: `
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:14px}
.btns:first-child{margin-top:0}
.btns button{margin:0;padding:8px;font-size:13px;letter-spacing:.02em;text-transform:none}`,

  statusRows: ({ match: { table: t } }) => [
    ['Tabellen', t ? `${t.pos}:a av ${t.teams} · ${t.points} p på ${t.played} matcher` : '—'],
  ],
  deviceRows: (s, ui) => [
    ['Display', `${ui.esc(s.board)}, ${s.fps.toFixed(0)} bilder/s`],
    ['Sensorer', ui.esc(s.sensors)],
  ],

  init(ui) {
    document.querySelectorAll('[data-event]').forEach(b => b.addEventListener('click',
      () => ui.act(() => ui.post('/api/event', { name: b.dataset.event }))));
  },
};
